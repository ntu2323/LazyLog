#include "shard_client_rpclib.h"

#include <cstring>

#include "../../rpc/common.h"
#include "../../rpc/log_entry.h"
#include "../../rpc/rpc_factory.h"
#include "../../utils/properties.h"
#include "glog/logging.h"

namespace lazylog {

ShardClientRPCLib::~ShardClientRPCLib() { Finalize(); }

void ShardClientRPCLib::InitializeConn(const Properties &p, const std::string &svr_uri, void *param) {
  (void)param;
  std::vector<std::string> parts = SeparateValue(svr_uri, ':');
  if (parts.size() < 2) throw Exception("shard server_uri must be host:port");
  std::string host = parts[0];
  uint16_t port = static_cast<uint16_t>(std::stoul(parts[1]));

  client_ = std::make_unique<rpc::client>(host, port);
  LOG(INFO) << "Connected to shard rpclib server at " << svr_uri;
}

void ShardClientRPCLib::Finalize() {
  if (client_) {
    client_.reset();
  }
}

void ShardClientRPCLib::AppendBatchAsync(const std::vector<LogEntry> &es, uint64_t from,
                                         uint32_t num, RPCToken &token) {
  std::vector<uint8_t> buf(8 * 1024 * 1024);  // 8MB max like eRPC
  size_t len = MultiSerializer(es, from, num, buf.data());
  std::string req(reinterpret_cast<char *>(buf.data()), len);

  std::lock_guard<std::mutex> lock(client_mu_);
  client_->call("AppendBatch", req);
  token.SetComplete();
}

uint64_t ShardClientRPCLib::AppendBatchAsync(const std::vector<LogEntry> &es, uint64_t from,
                                            uint64_t to, uint32_t itrv, RPCToken &token) {
  std::vector<uint8_t> buf(8 * 1024 * 1024);
  uint64_t actual_end = to;
  size_t len = MultiSerializer(es, from, actual_end, itrv, buf.data());
  std::string req(reinterpret_cast<char *>(buf.data()), len);

  std::lock_guard<std::mutex> lock(client_mu_);
  client_->call("AppendBatch", req);
  token.SetComplete();
  return actual_end;
}

void ShardClientRPCLib::UpdateGlobalIdxAsync(const uint64_t idx, RPCToken &tkn) {
  std::lock_guard<std::mutex> lock(client_mu_);
  client_->call("UpdateGlobalIdx", idx);
  tkn.SetComplete();
}

bool ShardClientRPCLib::ReadEntry(const uint64_t idx, LogEntry &e) {
  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("ReadEntry", idx).as<std::string>();
  if (resp.size() <= sizeof(int)) {  // Status / error response
    return false;
  }
  Deserializer(e, reinterpret_cast<const uint8_t *>(resp.data()));
  return true;
}

void ShardClientRPCLib::ReplicateBatchAsync(const uint8_t *buf, size_t size, RPCToken &token) {
  std::string req(reinterpret_cast<const char *>(buf), size);
  std::lock_guard<std::mutex> lock(client_mu_);
  client_->call("ReplicateBatch", req);
  token.SetComplete();
}

#ifdef CORFU
void ShardClientRPCLib::ReadBatchAsync(const uint64_t start_idx, const uint64_t end_idx,
                                       RPCToken &token) {
  (void)start_idx;
  (void)end_idx;
  token.SetComplete();
}

bool ShardClientRPCLib::AppendEntry(const LogEntry &e) {
  std::vector<uint8_t> buf(8192);
  size_t len = Serializer(e, buf.data());
  std::string req(reinterpret_cast<char *>(buf.data()), len);
  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("AppendEntry", req).as<std::string>();
  if (resp.size() <= sizeof(int)) return false;
  return true;
}

void ShardClientRPCLib::SetRemoteIdOffset(int input) { remote_id_offset_ = input; }
#endif

const bool registered_shard_rpclib = RPCFactory::RegisterRPC("shard_rpclib", []() {
  return std::dynamic_pointer_cast<RPCTransport>(std::make_shared<ShardClientRPCLib>());
});

void EnsureShardClientRPCLibRegistered() { (void)registered_shard_rpclib; }

}  // namespace lazylog
