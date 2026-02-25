#pragma once

#include <dirent.h>

#include <condition_variable>
#include <map>
#include <shared_mutex>
#include <thread>

#ifdef LAZYLOG_HAVE_ERPC
#include "../../rpc/erpc_transport.h"
#else
#include "../../rpc/transport.h"
#endif
#include "glog/logging.h"
#include "shard_client_interface.h"

namespace lazylog {

class RPCLibShardServer;

class ShardServerMetrics {
   public:
    std::atomic<uint64_t> num_slow_path_reads;
    std::atomic<uint64_t> num_fast_path_reads;

    friend std::ostream &operator<<(std::ostream &out, const ShardServerMetrics &B);
};

class ShardServer
#ifdef LAZYLOG_HAVE_ERPC
    : public ERPCTransport
#else
    : public RPCTransport
#endif
{
    friend class RPCLibShardServer;

   public:
    ShardServer();
    ~ShardServer();

    void InitializeConn(const Properties &p, const std::string &svr, void *param) override {
        LOG(ERROR) << "This is a server RPC transport";
        throw Exception("Wrong rpc transport type");
    }
    void Initialize(const Properties &p) override;
    void Finalize() override;

    /// Initialize only storage state (stripe_unit_size_, folder_path_, mkdir). Used by rpclib server.
    static void InitStorageState(const Properties &p);

    /// Buffer-based handlers for use by rpclib server. resp_len is in/out.
    static void HandleAppendBatch(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len);
    static void HandleReplicateBatch(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len);
    static void HandleReadEntry(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len);
    static void HandleUpdateGlobalIdx(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len);

   protected:
    static void DoProgressBackups();

    static void addToEntryCache(uint64_t base_idx, const uint8_t *buf);
    static std::string getDataFilePath(uint64_t base_idx);
    static int writeFromCacheToDisk(uint64_t base_idx);
    static int loadFromDiskToCache(uint64_t base_idx);
    static bool allRPCCompleted(std::vector<RPCToken> &tokens);
    static bool processExistingDataFiles();
    static void backgroundFsync();

#ifdef LAZYLOG_HAVE_ERPC
    static void AppendBatchHandler(erpc::ReqHandle *req_handle, void *context);
    static void ReplicateBatchHandler(erpc::ReqHandle *req_handle, void *context);
    static void ReadEntryHandler(erpc::ReqHandle *req_handle, void *context);
    static void UpdateGlobalIdxHandler(erpc::ReqHandle *req_handle, void *context);
#ifdef CORFU
    static void ReadBatchHandler(erpc::ReqHandle *req_handle, void *context);
    static size_t collectBatchEntries(const uint64_t start_idx, const uint64_t end_idx, uint8_t *buf);
    static void AppendEntryHandler(erpc::ReqHandle *req_handle, void *context);
    static void addToEntryCacheAsync(uint64_t base_idx, const uint8_t *buf);
#endif
    static void server_func(const Properties &p);
    static void read_server_func(const Properties &p, int t_id);
#endif

   protected:
    static std::unordered_map<std::string, std::shared_ptr<ShardClientInterface>> backups_;
    static std::unordered_map<uint64_t, std::vector<LogEntry>> entries_cache_set_;
    static std::map<uint64_t, int> entries_fd_set_;
    static std::unordered_map<uint64_t, size_t> cache_size_;
    static size_t stripe_unit_size_;
    static int shard_num_;
    static int shard_id_;
    static std::string folder_path_;
    static std::shared_mutex cache_rw_lock_;
    static std::condition_variable_any cache_write_cv_;
    static ShardServerMetrics metrics_;
    static uint64_t replicated_index_;
    static uint64_t global_index_;
    static bool terminate_;

    std::vector<std::thread> server_threads_;
    std::thread fsync_thread_;
    bool is_primary_;
#ifdef CORFU
    static int entry_fd_;
    static uint64_t entry_size_;
    static std::unordered_map<uint64_t, std::atomic<int>> cache_size_atomic_;
#endif
};
}  // namespace lazylog
