#include "rpclib_shard_server.h"

#include <chrono>

#include "../../rpc/common.h"
#include "../../rpc/rpc_factory.h"
#include "../../utils/properties.h"
#include "glog/logging.h"

namespace lazylog {

RPCLibShardServer::~RPCLibShardServer() { Finalize(); }

void RPCLibShardServer::Initialize(const Properties &p) {
  ShardServer::InitStorageState(p);

  std::string server_uri = p.GetProperty(PROP_SHD_SVR_URI, PROP_SHD_SVR_URI_DEFAULT);
  std::vector<std::string> parts = SeparateValue(server_uri, ':');
  if (parts.size() < 2) throw Exception("shard.server_uri must be host:port");
  port_ = static_cast<uint16_t>(std::stoul(parts.back()));

#ifndef CORFU
  if (p.GetProperty("leader", "false") == "true") {
    const std::vector<std::string> backup_uri =
        SeparateValue(p.GetProperty(PROP_SHD_BACKUP_URI, PROP_SHD_BACKUP_URI_DEFAULT), ',');
    std::string shard_transport = p.GetProperty("shard.client_transport", "shard_rpclib");
    for (auto &b : backup_uri) {
      auto cli =
          std::dynamic_pointer_cast<ShardClientInterface>(RPCFactory::CreateRPCTransport(shard_transport));
      if (!cli) throw Exception("shard.client_transport must be shard_rpclib");
      ShardServer::backups_[b] = cli;
      ShardServer::backups_[b]->InitializeConn(p, b, nullptr);
    }
  }
#endif

  server_ = std::make_unique<rpc::server>(port_);

#ifdef CORFU
  server_->bind("AppendEntry", [](std::string req) {
    std::vector<uint8_t> resp_buf(kMaxRespSize);
    size_t resp_len = 0;
    ShardServer::HandleAppendEntry(reinterpret_cast<const uint8_t *>(req.data()), req.size(),
                                  resp_buf.data(), &resp_len);
    return std::string(reinterpret_cast<char *>(resp_buf.data()), resp_len);
  });
#endif

  server_->bind("AppendBatch", [](std::string req) {
    std::vector<uint8_t> resp_buf(kMaxRespSize);
    size_t resp_len = 0;
    ShardServer::HandleAppendBatch(reinterpret_cast<const uint8_t *>(req.data()), req.size(),
                                   resp_buf.data(), &resp_len);
    return *reinterpret_cast<int *>(resp_buf.data());
  });

  server_->bind("ReplicateBatch", [](std::string req) {
    std::vector<uint8_t> resp_buf(kMaxRespSize);
    size_t resp_len = 0;
    ShardServer::HandleReplicateBatch(reinterpret_cast<const uint8_t *>(req.data()), req.size(),
                                      resp_buf.data(), &resp_len);
    return static_cast<int>(*reinterpret_cast<Status *>(resp_buf.data()));
  });

  server_->bind("ReadEntry", [](uint64_t idx) {
    std::vector<uint8_t> resp_buf(kMaxRespSize);
    size_t resp_len = 0;
    ShardServer::HandleReadEntry(reinterpret_cast<const uint8_t *>(&idx), sizeof(idx),
                                 resp_buf.data(), &resp_len);
    return std::string(reinterpret_cast<char *>(resp_buf.data()), resp_len);
  });

  server_->bind("UpdateGlobalIdx", [](uint64_t idx) {
    std::vector<uint8_t> resp_buf(kMaxRespSize);
    size_t resp_len = 0;
    ShardServer::HandleUpdateGlobalIdx(reinterpret_cast<const uint8_t *>(&idx), sizeof(idx),
                                       resp_buf.data(), &resp_len);
    return *reinterpret_cast<int *>(resp_buf.data());
  });

  server_thread_ = std::thread(ServerThread, this, port_);
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  LOG(INFO) << "Shard rpclib server listening on port " << port_;

  while (run_) {
    std::this_thread::sleep_for(std::chrono::seconds(1));
  }
}

void RPCLibShardServer::Finalize() {
  RPCTransport::Stop();
  if (server_) {
    server_->stop();
  }
  if (server_thread_.joinable()) {
    server_thread_.join();
  }
  for (auto &b : ShardServer::backups_) {
    b.second->Finalize();
  }
}

void RPCLibShardServer::ServerThread(RPCLibShardServer *self, uint16_t /*port*/) {
  if (self->server_) {
    self->server_->async_run(1);
  }
}

const bool registered_shard_rpclib_svr = RPCFactory::RegisterRPC("shard_rpclib_svr", []() {
  return std::dynamic_pointer_cast<RPCTransport>(std::make_shared<RPCLibShardServer>());
});

}  // namespace lazylog
