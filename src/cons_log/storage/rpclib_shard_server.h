#pragma once

#include <memory>
#include <thread>

#include "../../rpc/transport.h"
#include "glog/logging.h"
#include "rpc/server.h"
#include "shard_server.h"

namespace lazylog {

class RPCLibShardServer : public RPCTransport {
 public:
  RPCLibShardServer() = default;
  ~RPCLibShardServer() override;

  void Initialize(const Properties &p) override;
  void InitializeConn(const Properties &p, const std::string &svr, void *param) override {
    (void)p;
    (void)svr;
    (void)param;
    LOG(ERROR) << "This is a server RPC transport";
    throw Exception("Wrong rpc transport type");
  }
  void Finalize() override;

 private:
  static void ServerThread(RPCLibShardServer *self, uint16_t port);

  std::unique_ptr<rpc::server> server_;
  std::thread server_thread_;
  uint16_t port_ = 0;
  static const size_t kMaxRespSize = 8192;
};

}  // namespace lazylog
