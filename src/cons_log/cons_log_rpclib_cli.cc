#include "cons_log_rpclib_cli.h"

#include "../rpc/common.h"
#include "../rpc/rpc_factory.h"
#include "../utils/properties.h"
#include "glog/logging.h"

namespace lazylog {

ConsensusLogRPCLibCli::~ConsensusLogRPCLibCli() { Finalize(); }

void ConsensusLogRPCLibCli::InitializeConn(const Properties &p, const std::string &server_uri, void *param) {
  (void)p;
  (void)param;
  std::vector<std::string> parts = SeparateValue(server_uri, ':');
  if (parts.size() < 2) throw Exception("cons_log server_uri must be host:port");
  std::string host = parts[0];
  uint16_t port = static_cast<uint16_t>(std::stoul(parts[1]));

  client_ = std::make_unique<rpc::client>(host, port);
  LOG(INFO) << "Connected to consensus log rpclib server at " << server_uri;
}

void ConsensusLogRPCLibCli::Finalize() {
  if (client_) {
    client_.reset();
  }
}

void ConsensusLogRPCLibCli::ReadEntry(const uint64_t l) { (void)l; }

void ConsensusLogRPCLibCli::ReadEntries(const uint64_t from, const uint64_t to) {
  (void)from;
  (void)to;
}

uint64_t ConsensusLogRPCLibCli::GetNumOrderedEntries() {
  std::lock_guard<std::mutex> lock(client_mu_);
  return client_->call("GetNumOrderedEntries").as<uint64_t>();
}

const bool registered = RPCFactory::RegisterRPC("conslog_rpclib_cli", []() {
  return std::dynamic_pointer_cast<RPCTransport>(std::make_shared<ConsensusLogRPCLibCli>());
});

}  // namespace lazylog
