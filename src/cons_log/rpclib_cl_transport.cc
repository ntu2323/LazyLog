#include "rpclib_cl_transport.h"

#include <chrono>
#include <thread>

#include "../rpc/common.h"
#include "../rpc/rpc_factory.h"
#include "../utils/properties.h"
#include "glog/logging.h"

namespace lazylog {

RPCLibConsLogTransport::RPCLibConsLogTransport() = default;

RPCLibConsLogTransport::~RPCLibConsLogTransport() { Finalize(); }

void RPCLibConsLogTransport::Initialize(const Properties &p) {
  std::string server_uri = p.GetProperty(PROP_CL_SVR_URI, PROP_CL_SVR_URI_DEFAULT);
  std::vector<std::string> parts = SeparateValue(server_uri, ':');
  if (parts.size() < 2) throw Exception("cons_log.server_uri must be host:port");
  port_ = static_cast<uint16_t>(std::stoul(parts.back()));
  pipelined_ = (p.GetProperty("cons_log.pipeline", "false") == "true");

  cons_log_ = std::make_unique<ConsensusLog>();
  cons_log_->Initialize(p, nullptr);

  server_ = std::make_unique<rpc::server>(port_);
  server_->bind("GetNumOrderedEntries", [this]() {
    return cons_log_->GetNumOrderedEntries();
  });
  server_->bind("ReadEntry", [this](uint64_t) { (void)this; });
  server_->bind("ReadEntries", [this](uint64_t, uint64_t) { (void)this; });

  server_thread_ = std::thread(ServerThread, this, port_);

  // Small delay so server is listening before we block in the loop
  std::this_thread::sleep_for(std::chrono::milliseconds(100));

  LOG(INFO) << "Consensus log rpclib server listening on port " << port_;

  if (pipelined_) {
    std::thread fetch_th([this]() {
      LOG(INFO) << "Fetch thread started";
      while (run_) {
        cons_log_->fetch();
      }
      LOG(INFO) << "Fetch thread stopped";
    });
    while (run_) {
      cons_log_->store(run_);
    }
    fetch_th.join();
  } else {
    while (run_) {
      cons_log_->fetchAndStore();
    }
  }
}

void RPCLibConsLogTransport::Finalize() {
  RPCTransport::Stop();
  if (cons_log_) {
    cons_log_->Finalize();
  }
  if (server_) {
    server_->stop();
  }
  if (server_thread_.joinable()) {
    server_thread_.join();
  }
}

void RPCLibConsLogTransport::ServerThread(RPCLibConsLogTransport *self, uint16_t /*port*/) {
  if (self->server_) {
    self->server_->async_run(1);
  }
}

const bool registered = RPCFactory::RegisterRPC("conslog_rpclib_svr", []() {
  return std::dynamic_pointer_cast<RPCTransport>(std::make_shared<RPCLibConsLogTransport>());
});

}  // namespace lazylog
