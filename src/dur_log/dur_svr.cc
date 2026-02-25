#include <signal.h>
#include <memory>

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

    dur_svr->Finalize();
    return 0;
};
