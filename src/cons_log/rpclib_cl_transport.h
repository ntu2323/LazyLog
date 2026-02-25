#pragma once

#include <memory>
#include <thread>

#include "../rpc/transport.h"
#include "cons_log.h"
#include "glog/logging.h"
#include "rpc/server.h"

namespace lazylog {

class RPCLibConsLogTransport : public RPCTransport {
 public:
  RPCLibConsLogTransport();
  ~RPCLibConsLogTransport() override;

  void Initialize(const Properties &p) override;
  void InitializeConn(const Properties &p, const std::string &svr, void *param) override {
    LOG(ERROR) << "This is a server RPC transport";
    throw Exception("Wrong rpc transport type");
  }
  void Finalize() override;

 private:
  static void ServerThread(RPCLibConsLogTransport *self, uint16_t port);

  std::unique_ptr<ConsensusLog> cons_log_;
  std::unique_ptr<rpc::server> server_;
  std::thread server_thread_;
  uint16_t port_ = 0;
  bool pipelined_ = false;
};

}  // namespace lazylog
