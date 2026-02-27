#pragma once

#include "../utils/properties.h"

namespace lazylog {

class RPCTransport {
   public:
    RPCTransport();
    virtual ~RPCTransport() = default;

    virtual void InitializeConn(const Properties &p, const std::string &svr_uri, void *param) = 0;
    virtual void Initialize(const Properties &p) = 0;
    virtual void Finalize() = 0;

    /// Called to make progress on in-flight async RPCs. Default no-op; eRPC overrides to run event loop once.
    virtual void DoProgress() {}

    static void Stop();
    static bool Running() { return run_; }

   protected:
    static bool run_;
};

}  // namespace lazylog
