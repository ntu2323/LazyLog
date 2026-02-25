#include <signal.h>

#include "../rpc/rpc_factory.h"
#include "../rpc/transport.h"
#include "../utils/properties.h"

void sigint_handler(int _signum) { lazylog::RPCTransport::Stop(); }

int main(int argc, const char *argv[]) {
    using namespace lazylog;

    signal(SIGINT, sigint_handler);
    Properties prop;
    ParseCommandLine(argc, argv, prop);

    if (prop.GetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "").empty()) {
        prop.SetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "conslog_rpclib_svr");
    }
    std::shared_ptr<RPCTransport> cons_svr = RPCFactory::CreateSvrRPCTransport(prop);
    if (!cons_svr) {
        return 1;
    }
    cons_svr->Initialize(prop);
    cons_svr->Finalize();
    return 0;
}