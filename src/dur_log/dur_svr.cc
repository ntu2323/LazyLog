#include <signal.h>
#include <chrono>
#include <memory>
#include <thread>

#include "../rpc/transport.h"
#include "../rpc/rpc_factory.h"
#include "../utils/properties.h"

void sigint_handler(int _signum) {
    lazylog::RPCTransport::Stop();
}

int main(int argc, const char *argv[]) {
    using namespace lazylog;

    signal(SIGINT, sigint_handler);
    Properties prop;
    ParseCommandLine(argc, argv, prop);

    if (prop.GetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "").empty()) {
        prop.SetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "durlog_rpclib_svr");
    }
    std::shared_ptr<RPCTransport> dur_svr = RPCFactory::CreateSvrRPCTransport(prop);
    dur_svr->Initialize(prop);

    while (RPCTransport::Running()) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
    }
    dur_svr->Finalize();
    return 0;
};
