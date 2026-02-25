#pragma once

#include <memory>
#include <mutex>

#include "cons_log_cli.h"
#include "glog/logging.h"
#include "rpc/client.h"

namespace lazylog {

class ConsensusLogRPCLibCli : public ConsensusLogCli {
 public:
  ConsensusLogRPCLibCli() = default;
  ~ConsensusLogRPCLibCli() override;

  void Initialize(const Properties &p) override {
    LOG(ERROR) << "This is a client RPC transport";
    throw Exception("Wrong rpc transport type");
  }
  void InitializeConn(const Properties &p, const std::string &server_uri, void *param) override;
  void Finalize() override;

  void ReadEntry(const uint64_t l) override;
  void ReadEntries(const uint64_t from, const uint64_t to) override;
  uint64_t GetNumOrderedEntries() override;

 private:
  std::unique_ptr<rpc::client> client_;
  std::mutex client_mu_;
};

}  // namespace lazylog
