#pragma once

#include "../../rpc/log_entry.h"
#include "../../rpc/rpc_token.h"
#include "../../rpc/transport.h"
#include "../../utils/properties.h"
#include "glog/logging.h"

namespace lazylog {

class ShardClientInterface : public virtual RPCTransport {
 public:
  virtual ~ShardClientInterface() = default;

  virtual void AppendBatchAsync(const std::vector<LogEntry> &es, uint64_t from, uint32_t num,
                                RPCToken &token) = 0;
  virtual uint64_t AppendBatchAsync(const std::vector<LogEntry> &es, uint64_t from, uint64_t to,
                                    uint32_t itrv, RPCToken &token) = 0;
  virtual void UpdateGlobalIdxAsync(const uint64_t idx, RPCToken &tkn) = 0;
  virtual bool ReadEntry(const uint64_t idx, LogEntry &e) = 0;
  virtual void ReplicateBatchAsync(const uint8_t *buf, size_t size, RPCToken &token) = 0;

#ifdef CORFU
  virtual void ReadBatchAsync(const uint64_t start_idx, const uint64_t end_idx, RPCToken &token) = 0;
  virtual bool AppendEntry(const LogEntry &e) = 0;
  virtual void SetRemoteIdOffset(int input) = 0;
#endif
};

}  // namespace lazylog
