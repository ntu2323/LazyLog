#pragma once

#include <memory>
#include <mutex>
#include <queue>

#include "dur_log_cli.h"
#include "glog/logging.h"
#include "rpc/client.h"

namespace lazylog {

/** Call to ensure durlog_rpclib_cli is linked (needed when cons_log uses it via factory). */
void EnsureDurabilityLogRPCLibCliRegistered();

class DurabilityLogRPCLibCli : public DurabilityLogCli {
 public:
  DurabilityLogRPCLibCli() = default;
  ~DurabilityLogRPCLibCli() override;

  void Initialize(const Properties &p) override {
    LOG(ERROR) << "This is a client RPC transport";
    throw Exception("Wrong rpc transport type");
  }
  void InitializeConn(const Properties &p, const std::string &server_uri, void *param) override;
  void Finalize() override;

  bool AppendEntry(const LogEntry &e) override;
  bool AppendEntryAsync(const LogEntry &e, std::shared_ptr<RPCToken> &token) override;
  std::tuple<uint64_t, uint64_t, uint16_t> GetNumDurEntry() override;
  uint32_t FetchUnorderedEntries(std::vector<LogEntry> &e, uint32_t max_entries_num) override;
  uint32_t FetchUnorderedEntries(std::vector<LogEntry> &e, uint64_t from, uint32_t max_entries_num) override;
  uint64_t DeleteOrderedEntries(std::vector<LogEntry::ReqID> &req_ids) override;
  int SpecRead(const uint64_t idx, LogEntry &e) override;
  void DeleteOrderedEntriesAsync(std::vector<LogEntry::ReqID> &req_ids) override;
  uint64_t ProcessFetchedEntries(const std::vector<LogEntry> &es,
                                 std::vector<LogEntry::ReqID> &req_ids) override;
  bool IsPrimary() override;
  bool CheckAndRunOnce() override;

#ifdef CORFU
  uint64_t getGSN() override;
  uint64_t getGSNBatch(uint64_t batchSize);  // CORFU extension, not in base
#endif

  void AddPendingReq(std::shared_ptr<RPCToken> &token) override;
  void CheckPendingReq() override;

 private:
  struct PendingAppend {
    LogEntry entry;
    std::shared_ptr<RPCToken> token;
  };
  struct PendingDelete {
    std::vector<LogEntry::ReqID> req_ids;
  };

  std::unique_ptr<rpc::client> client_;
  std::string host_;
  uint16_t port_ = 0;
  bool is_primary_ = false;
  std::mutex client_mu_;

  std::queue<PendingAppend> pending_append_;
  std::queue<PendingDelete> pending_delete_;
  RPCToken rpc_tkn_;
};

}  // namespace lazylog
