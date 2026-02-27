#pragma once

#include <memory>
#include <mutex>

#include "../../rpc/log_entry.h"
#include "../../rpc/rpc_token.h"
#include "glog/logging.h"
#include "rpc/client.h"
#include "shard_client_interface.h"

namespace lazylog {

/** Call to ensure shard_rpclib is linked (needed when NaiveBackend uses it via factory). */
void EnsureShardClientRPCLibRegistered();

class ShardClientRPCLib : public ShardClientInterface {
 public:
  ShardClientRPCLib() = default;
  ~ShardClientRPCLib() override;

  void InitializeConn(const Properties &p, const std::string &svr_uri, void *param) override;
  void Initialize(const Properties &p) override {
    LOG(ERROR) << "This is a client RPC transport";
    throw Exception("Wrong rpc transport type");
  }
  void Finalize() override;

  void AppendBatchAsync(const std::vector<LogEntry> &es, uint64_t from, uint32_t num,
                        RPCToken &token) override;
  uint64_t AppendBatchAsync(const std::vector<LogEntry> &es, uint64_t from, uint64_t to,
                            uint32_t itrv, RPCToken &token) override;
  void UpdateGlobalIdxAsync(const uint64_t idx, RPCToken &tkn) override;
  bool ReadEntry(const uint64_t idx, LogEntry &e) override;
  void ReplicateBatchAsync(const uint8_t *buf, size_t size, RPCToken &token) override;

#ifdef CORFU
  void ReadBatchAsync(const uint64_t start_idx, const uint64_t end_idx, RPCToken &token) override;
  bool AppendEntry(const LogEntry &e) override;
  void SetRemoteIdOffset(int input) override;
#endif

 private:
  std::unique_ptr<rpc::client> client_;
  std::mutex client_mu_;
#ifdef CORFU
  int remote_id_offset_ = 0;
#endif
};

}  // namespace lazylog
