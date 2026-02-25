#include "shard_server.h"
#include "../rpc/rpc_factory.h"
#include "rpclib_shard_server.h"
#include "signal.h"

void sigint_handler(int _signum) { lazylog::RPCTransport::Stop(); }

int main(int argc, const char *argv[]) {
    using namespace lazylog;

    signal(SIGINT, sigint_handler);

    Properties prop;
    ParseCommandLine(argc, argv, prop);

    if (prop.GetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "").empty()) {
#ifdef LAZYLOG_HAVE_ERPC
        prop.SetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "shard_erpc_svr");
#else
        prop.SetProperty(RPCFactory::SVR_RPC_NAME_PROPERTY, "shard_rpclib_svr");
#endif
    }
    std::shared_ptr<RPCTransport> shd_svr = RPCFactory::CreateSvrRPCTransport(prop);
    if (!shd_svr) {
        LOG(FATAL) << "Unknown server.rpc_transport (use shard_erpc_svr or shard_rpclib_svr)";
    }
    shd_svr->Initialize(prop);
    shd_svr->Finalize();

    return 0;
}