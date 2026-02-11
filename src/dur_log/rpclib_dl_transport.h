#pragma once

#include <memory>
#include <string>
#include <thread>

#include "../rpc/transport.h"
#include "../utils/properties.h"
#include "glog/logging.h"

namespace rpc {
class server;
}

namespace lazylog {

class DurabilityLog;

class RPCLibDurLogTransport : public RPCTransport {
   public:
    RPCLibDurLogTransport();
    ~RPCLibDurLogTransport() override;

    void Initialize(const Properties &p) override;
    void InitializeConn(const Properties &p, const std::string &svr, void *param) override {
        LOG(ERROR) << "This is a server RPC transport";
        throw Exception("Wrong rpc transport type");
    }
    void Finalize() override;

   private:
    void runServer();

    std::unique_ptr<DurabilityLog> dur_log_;
    std::unique_ptr<::rpc::server> server_;
    std::thread server_thread_;
    uint16_t port_;
    int worker_count_;
};

}  // namespace lazylog
