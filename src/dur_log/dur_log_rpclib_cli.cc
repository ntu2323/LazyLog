#include "dur_log_rpclib_cli.h"

#include <cstring>

#include "../rpc/log_entry.h"
#include "../rpc/rpc_factory.h"
#include "../rpc/common.h"
#include "../utils/properties.h"
#include "glog/logging.h"

namespace lazylog {

DurabilityLogRPCLibCli::~DurabilityLogRPCLibCli() { Finalize(); }

void DurabilityLogRPCLibCli::InitializeConn(const Properties &p, const std::string &server_uri, void *param) {
  std::vector<std::string> parts = SeparateValue(server_uri, ':');
  if (parts.size() < 2) throw Exception("dur_log server_uri must be host:port");
  host_ = parts[0];
  port_ = static_cast<uint16_t>(std::stoul(parts[1]));
  is_primary_ = (server_uri == p.GetProperty(PROP_DL_PRI_URI, PROP_DL_PRI_URI_DEFAULT));

  client_ = std::make_unique<rpc::client>(host_, port_);
  try {
    client_->call("GetNumDurEntry");  // lightweight handshake
  } catch (...) {
    LOG(WARNING) << "Durability log rpclib server at " << server_uri << " not ready yet";
  }
  LOG(INFO) << "Connected to durability log rpclib server at " << server_uri;
}

void DurabilityLogRPCLibCli::Finalize() {
  if (client_) {
    client_.reset();
  }
}

bool DurabilityLogRPCLibCli::AppendEntry(const LogEntry &e) {
  std::vector<uint8_t> buf(8192);
  size_t len = Serializer(e, buf.data());
  std::string req(reinterpret_cast<char *>(buf.data()), len);

  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("AppendEntry", req).as<std::string>();
  if (resp.size() < sizeof(uint64_t)) return false;
  return true;
}

bool DurabilityLogRPCLibCli::AppendEntryAsync(const LogEntry &e, std::shared_ptr<RPCToken> &token) {
  pending_append_.push({e, token});
  return true;
}

std::tuple<uint64_t, uint64_t, uint16_t> DurabilityLogRPCLibCli::GetNumDurEntry() {
  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("GetNumDurEntry").as<std::string>();
  if (resp.size() < 2 * sizeof(uint64_t) + sizeof(uint16_t))
    return {0, 0, 0};
  const uint8_t *buf = reinterpret_cast<const uint8_t *>(resp.data());
  uint64_t n_dur = *reinterpret_cast<const uint64_t *>(buf);
  uint64_t n_ordered = *reinterpret_cast<const uint64_t *>(buf + sizeof(uint64_t));
  uint16_t view = *reinterpret_cast<const uint16_t *>(buf + 2 * sizeof(uint64_t));
  return {n_dur, n_ordered, view};
}

uint32_t DurabilityLogRPCLibCli::FetchUnorderedEntries(std::vector<LogEntry> &e, uint32_t max_entries_num) {
  std::string req(sizeof(uint32_t), '\0');
  *reinterpret_cast<uint32_t *>(&req[0]) = max_entries_num;

  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("FetchUnorderedEntries", req).as<std::string>();
  if (resp.empty()) return 0;
  MultiDeserializer(e, reinterpret_cast<const uint8_t *>(resp.data()));
  return static_cast<uint32_t>(e.size());
}

uint32_t DurabilityLogRPCLibCli::FetchUnorderedEntries(std::vector<LogEntry> &e, uint64_t from,
                                                       uint32_t max_entries_num) {
  return FetchUnorderedEntries(e, max_entries_num);
}

uint64_t DurabilityLogRPCLibCli::DeleteOrderedEntries(std::vector<LogEntry::ReqID> &req_ids) {
  std::vector<uint8_t> buf(8192);
  size_t len = ReqIdSerializer(req_ids, buf.data());
  std::string req(reinterpret_cast<char *>(buf.data()), len);

  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("DeleteOrderedEntries", req).as<std::string>();
  if (resp.size() < sizeof(uint64_t)) return 0;
  return *reinterpret_cast<const uint64_t *>(resp.data());
}

int DurabilityLogRPCLibCli::SpecRead(const uint64_t idx, LogEntry &e) {
  std::string req(sizeof(uint64_t), '\0');
  *reinterpret_cast<uint64_t *>(&req[0]) = idx;

  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("SpecRead", req).as<std::string>();
  if (resp.size() < sizeof(int)) return -1;
  int ret = *reinterpret_cast<const int *>(resp.data());
  if (ret <= 0) return ret;
  Deserializer(e, reinterpret_cast<const uint8_t *>(resp.data()));
  return 1;
}

void DurabilityLogRPCLibCli::DeleteOrderedEntriesAsync(std::vector<LogEntry::ReqID> &req_ids) {
  rpc_tkn_.Reset();
  pending_delete_.push({std::move(req_ids)});
}

uint64_t DurabilityLogRPCLibCli::ProcessFetchedEntries(const std::vector<LogEntry> &es,
                                                      std::vector<LogEntry::ReqID> &req_ids) {
  return 0;
}

bool DurabilityLogRPCLibCli::IsPrimary() { return is_primary_; }

bool DurabilityLogRPCLibCli::CheckAndRunOnce() {
  if (!pending_append_.empty()) {
    PendingAppend pa = std::move(pending_append_.front());
    pending_append_.pop();
    std::vector<uint8_t> buf(8192);
    size_t len = Serializer(pa.entry, buf.data());
    std::string req(reinterpret_cast<char *>(buf.data()), len);
    std::lock_guard<std::mutex> lock(client_mu_);
    client_->call("AppendEntry", req);
    if (pa.token) pa.token->SetComplete();
    return true;
  }
  if (!pending_delete_.empty()) {
    PendingDelete pd = std::move(pending_delete_.front());
    pending_delete_.pop();
    std::vector<uint8_t> buf(8192);
    size_t len = ReqIdSerializer(pd.req_ids, buf.data());
    std::string req(reinterpret_cast<char *>(buf.data()), len);
    std::lock_guard<std::mutex> lock(client_mu_);
    client_->call("DeleteOrderedEntries", req);
    rpc_tkn_.SetComplete();
    return true;
  }
  return rpc_tkn_.Complete();
}

void DurabilityLogRPCLibCli::AddPendingReq(std::shared_ptr<RPCToken> &token) {
  if (!pending_append_.empty() && pending_append_.back().token == nullptr)
    pending_append_.back().token = token;
}

void DurabilityLogRPCLibCli::CheckPendingReq() {
  if (pending_append_.empty()) return;
  CheckAndRunOnce();
}

#ifdef CORFU
uint64_t DurabilityLogRPCLibCli::getGSN() {
  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("GetGSN").as<std::string>();
  if (resp.size() < sizeof(uint64_t)) return UINT64_MAX;
  return *reinterpret_cast<const uint64_t *>(resp.data());
}

uint64_t DurabilityLogRPCLibCli::getGSNBatch(uint64_t batchSize) {
  std::string req(sizeof(uint64_t), '\0');
  *reinterpret_cast<uint64_t *>(&req[0]) = batchSize;
  std::lock_guard<std::mutex> lock(client_mu_);
  std::string resp = client_->call("GetGSNBatch", req).as<std::string>();
  if (resp.size() < sizeof(uint64_t)) return UINT64_MAX;
  return *reinterpret_cast<const uint64_t *>(resp.data());
}
#endif

const bool registered = RPCFactory::RegisterRPC("durlog_rpclib_cli", []() {
  return std::dynamic_pointer_cast<RPCTransport>(std::make_shared<DurabilityLogRPCLibCli>());
});

void EnsureDurabilityLogRPCLibCliRegistered() { (void)registered; }

}  // namespace lazylog
