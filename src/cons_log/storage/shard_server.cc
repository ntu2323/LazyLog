#include "shard_server.h"

#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include "../../rpc/common.h"
#include "../../rpc/rpc_factory.h"
#include "sys/mman.h"

namespace lazylog {

std::unordered_map<std::string, std::shared_ptr<ShardClientInterface>> ShardServer::backups_;
std::unordered_map<uint64_t, std::vector<LogEntry>> ShardServer::entries_cache_set_;
std::map<uint64_t, int> ShardServer::entries_fd_set_;
std::unordered_map<uint64_t, size_t> ShardServer::cache_size_;
std::shared_mutex ShardServer::cache_rw_lock_;
std::condition_variable_any ShardServer::cache_write_cv_;
ShardServerMetrics ShardServer::metrics_ = {};
size_t ShardServer::stripe_unit_size_ = 0;
std::string ShardServer::folder_path_ = "";
uint64_t ShardServer::global_index_ = 0;
uint64_t ShardServer::replicated_index_ = 0;
int ShardServer::shard_num_ = 0;
int ShardServer::shard_id_ = 0;
bool ShardServer::terminate_ = false;
#ifdef CORFU
uint64_t ShardServer::entry_size_ = 0;
int ShardServer::entry_fd_ = -1;
std::unordered_map<uint64_t, std::atomic<int>> ShardServer::cache_size_atomic_;
#endif

std::ostream &operator<<(std::ostream &out, ShardServerMetrics const &metrics) {
    out << "metrics: " << std::endl
        << "\tnum_slow_path_reads: " << metrics.num_slow_path_reads << std::endl
        << "\tnum_fast_path_reads: " << metrics.num_fast_path_reads << std::endl;
    return out;
}

void ShardServer::InitStorageState(const Properties &p) {
    stripe_unit_size_ = std::stoi(p.GetProperty(PROP_SHD_STRIPE_SIZE, PROP_SHD_STRIPE_SIZE_DEFAULT));
    shard_num_ = std::stoi(p.GetProperty("shard.num", "1"));
    shard_id_ = std::stoi(p.GetProperty("shard.id", "0"));
    folder_path_ = p.GetProperty(PROP_SHD_FOLDER_PATH, PROP_SHD_FOLDER_PATH_DEFAULT);
    replicated_index_ = std::stoull(p.GetProperty("shard.replicated_index", "0"));
    global_index_ = std::stoull(p.GetProperty("shard.global_index", "0"));

    struct stat info;
    if (::stat(folder_path_.c_str(), &info) != 0 || !S_ISDIR(info.st_mode)) {
        if (::mkdir(folder_path_.c_str(), 0777) != 0) {
            LOG(ERROR) << "Can't make directory, error: " << strerror(errno);
            throw Exception("Can't make directory");
        }
    }
}

void ShardServer::DoProgressBackups() {
    for (auto &b : backups_) b.second->DoProgress();
}

void ShardServer::HandleAppendBatch(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len) {
    (void)req_len;
    auto num = *reinterpret_cast<const uint32_t *>(req);
    LogEntry first_e_in_batch;
    Deserializer(first_e_in_batch, req + sizeof(uint32_t));
    uint64_t big_stripe_unit_size = stripe_unit_size_ * shard_num_;
    uint64_t base_idx = first_e_in_batch.log_idx / big_stripe_unit_size * big_stripe_unit_size;

    std::vector<RPCToken> tokens;
    tokens.reserve(backups_.size());
    for (auto &b : backups_) {
        tokens.emplace_back();
        b.second->ReplicateBatchAsync(req, req_len, tokens.back());
        DoProgressBackups();
    }

    {
        std::unique_lock<std::shared_mutex> write_lock(cache_rw_lock_);
        addToEntryCache(base_idx, req);
        if (entries_cache_set_[base_idx].size() >= static_cast<size_t>(stripe_unit_size_))
            writeFromCacheToDisk(base_idx);
    }

    while (!allRPCCompleted(tokens)) {
        DoProgressBackups();
    }

    {
        std::unique_lock<std::shared_mutex> write_lock(cache_rw_lock_);
        replicated_index_ = entries_cache_set_[base_idx].back().log_idx;
    }
    cache_write_cv_.notify_all();

    *reinterpret_cast<int *>(resp) = 0;
    *resp_len = sizeof(int);
}

#ifdef CORFU
void ShardServer::HandleAppendEntry(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len) {
    (void)req_len;
    LogEntry e;
    Deserializer(e, req);
    uint64_t big_stripe_unit_size = stripe_unit_size_ * shard_num_;
    uint64_t base_idx = e.log_idx / big_stripe_unit_size * big_stripe_unit_size;
    addToEntryCacheAsync(base_idx, req);
    *reinterpret_cast<int *>(resp) = 0;
    *reinterpret_cast<int *>(resp + sizeof(int)) = 0;
    *resp_len = 2 * sizeof(int);  // > sizeof(int) so client treats as success
}
#endif

void ShardServer::HandleReplicateBatch(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len) {
    (void)req_len;
    LogEntry first_e_in_batch;
    Deserializer(first_e_in_batch, req + sizeof(uint32_t));
    uint64_t big_stripe_unit_size = stripe_unit_size_ * shard_num_;
    uint64_t base_idx = first_e_in_batch.log_idx / big_stripe_unit_size * big_stripe_unit_size;

    addToEntryCache(base_idx, req);

    *reinterpret_cast<Status *>(resp) = Status::OK;
    if (entries_cache_set_[base_idx].size() >= static_cast<size_t>(stripe_unit_size_)) {
        if (writeFromCacheToDisk(base_idx) < 0) *reinterpret_cast<Status *>(resp) = Status::ERROR;
    }
    *resp_len = sizeof(Status);
}

void ShardServer::HandleReadEntry(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len) {
    (void)req_len;
    uint64_t idx = *reinterpret_cast<const uint64_t *>(req);
    uint64_t big_stripe_unit_size = stripe_unit_size_ * shard_num_;
    uint64_t base_idx = idx / big_stripe_unit_size * big_stripe_unit_size;
    uint64_t local_cache_idx = (idx - base_idx) / shard_num_;
    size_t len = 0;
    bool slow_path_exercized = false;
    {
        std::shared_lock<std::shared_mutex> read_lock(cache_rw_lock_);
        while (1) {
            if (entries_cache_set_.find(base_idx) == entries_cache_set_.end()) {
                read_lock.unlock();
                bool loaded_by_me = false;
                bool loaded = false;
                {
                    std::unique_lock<std::shared_mutex> write_lock(cache_rw_lock_);
                    if (entries_cache_set_.find(base_idx) == entries_cache_set_.end()) {
                        loaded_by_me = loaded = loadFromDiskToCache(base_idx) == 0;
                    } else {
                        loaded = true;
                    }
                }
                if (loaded_by_me) cache_write_cv_.notify_all();
                read_lock.lock();
                if (!loaded && entries_cache_set_.find(base_idx) == entries_cache_set_.end()) {
                    cache_write_cv_.wait(read_lock);
                    slow_path_exercized = true;
                    continue;
                }
            }

            if (local_cache_idx >= entries_cache_set_[base_idx].size() || idx > replicated_index_ ||
                idx > global_index_) {
                cache_write_cv_.wait(read_lock);
                slow_path_exercized = true;
                continue;
            }

            len = Serializer(entries_cache_set_[base_idx][local_cache_idx], resp);
            break;
        }
    }
    if (slow_path_exercized)
        metrics_.num_slow_path_reads++;
    else
        metrics_.num_fast_path_reads++;
    *resp_len = len;
}

void ShardServer::HandleUpdateGlobalIdx(const uint8_t *req, size_t req_len, uint8_t *resp, size_t *resp_len) {
    (void)req_len;
    uint64_t global_idx = *reinterpret_cast<const uint64_t *>(req);
    {
        std::unique_lock<std::shared_mutex> lock(cache_rw_lock_);
        global_index_ = global_idx;
    }
    cache_write_cv_.notify_all();
    *reinterpret_cast<int *>(resp) = 0;
    *resp_len = sizeof(int);
}

void ShardServer::addToEntryCache(uint64_t base_idx, const uint8_t *buf) {
    // here we assume the rpc only sends entries for the same stripe unit, which is enforced on CL
    int fd = 0;
    if (entries_cache_set_.find(base_idx) == entries_cache_set_.end()) {
        // not in cache but could be on disk
        if (loadFromDiskToCache(base_idx) < 0) {
            // not even on disk, have to create file and data structures
            entries_cache_set_[base_idx] = {};
            cache_size_[base_idx] = 0;
            fd = open(getDataFilePath(base_idx).c_str(), O_RDWR | O_CREAT | O_TRUNC, 0666);
            if (fd < 0) {
                LOG(ERROR) << "Can't open file for write of base idx " << base_idx;
                return;
            }
            entries_fd_set_[base_idx] = fd;
        }
    } else {
        // entries in cache, get fd for file
        fd = entries_fd_set_[base_idx];
    }

    size_t batch_len =
        MultiDeserializer(entries_cache_set_[base_idx], buf) - sizeof(uint32_t);  // does not contain the leading size
    cache_size_[base_idx] += batch_len;
    LOG(INFO) << "cache " << base_idx << ": " << entries_cache_set_[base_idx].size() << " entries, "
              << cache_size_[base_idx] << "B in total";

    if (write(fd, buf + sizeof(uint32_t), batch_len) != batch_len) {
        LOG(WARNING) << "Writing less bytes than expected";
    }
}

#ifdef CORFU
void ShardServer::addToEntryCacheAsync(uint64_t base_idx, const uint8_t *buf) {
    int fd = 0;
    int len = 0;

    std::shared_lock<std::shared_mutex> read_lock(cache_rw_lock_);
    if (entries_fd_set_.find(base_idx) == entries_fd_set_.end()) {
        read_lock.unlock();
        {
            std::unique_lock<std::shared_mutex> write_lock(cache_rw_lock_);
            if (entries_fd_set_.find(base_idx) == entries_fd_set_.end()) {
                cache_size_atomic_[base_idx] = 0;
                fd = open(getDataFilePath(base_idx).c_str(), O_RDWR | O_CREAT | O_TRUNC, 0666);
                if (fd < 0) {
                    LOG(ERROR) << "Can't open file for write of base idx " << base_idx << ": " << strerror(errno);
                    return;
                }
                entries_fd_set_[base_idx] = fd;
            }
        }
    } else {
        fd = entries_fd_set_[base_idx];
        read_lock.unlock();
    }

    LogEntry e;
    size_t entry_len = Deserializer(e, buf);
    uint64_t local_idx = (e.log_idx - base_idx) / shard_num_;

    if (len = pwrite(fd, buf, entry_len, entry_len * local_idx) != entry_len) {
        LOG(WARNING) << "Writing less bytes than expected " << len;
    }
    if (entry_size_ == 0) {
        entry_size_ = entry_len;
        LOG(WARNING) << "setting entry size " << entry_size_;
    }
    cache_size_atomic_[base_idx].fetch_add(1);
}
#endif

std::string ShardServer::getDataFilePath(uint64_t base_idx) {
    return folder_path_ + "/entries_" + std::to_string(base_idx) + "_r_" + std::to_string(shard_id_) + ".dat";
}


int ShardServer::writeFromCacheToDisk(uint64_t base_idx) {
#ifdef CORFU
    std::unique_lock<std::shared_mutex> write_lock(cache_rw_lock_);
    auto it = entries_fd_set_.find(base_idx);
    if (it == entries_fd_set_.end()) {
        LOG(ERROR) << "File not open for base idx " << base_idx;
    } else {
        close(it->second);
        entries_fd_set_.erase(base_idx);
        cache_size_atomic_.erase(base_idx);
    }
#else
    auto it = entries_fd_set_.find(base_idx);
    if (it != entries_fd_set_.end()) {
        close(it->second);
    } else {
        LOG(ERROR) << "File not open for base idx " << base_idx;
    }
#endif

    return 0;
}

int ShardServer::loadFromDiskToCache(uint64_t base_idx) {
    int fd = open(getDataFilePath(base_idx).c_str(), O_RDONLY);
    if (fd < 0) {
        LOG(INFO) << "Can't open data file of base idx " << base_idx;
        return fd;
    }
    struct stat info;
    if (fstat(fd, &info) < 0) {
        LOG(ERROR) << "Can't stat data file of base idx " << base_idx;
        close(fd);
        return errno;
    }
    uint8_t *buf = static_cast<uint8_t *>(mmap(0, info.st_size, PROT_READ, MAP_FILE | MAP_PRIVATE, fd, 0));
    if (buf == MAP_FAILED) {
        LOG(ERROR) << "Can't mmap data file of base idx " << base_idx;
        return -1;
    }
    entries_cache_set_[base_idx].clear();
    MultiDeserializer(entries_cache_set_[base_idx], buf, info.st_size);
    // if entry is not fully filled, keep fd open and populate size
    if (info.st_size < stripe_unit_size_) {
        cache_size_[base_idx] = info.st_size;
        entries_fd_set_[base_idx] = fd;
    } else {
        close(fd);
    }

    munmap(buf, info.st_size);

    return 0;
}

bool ShardServer::allRPCCompleted(std::vector<RPCToken> &tokens) {
    for (auto &t : tokens) {
        if (!t.Complete()) return false;
    }
    return true;
}

}  // namespace lazylog
