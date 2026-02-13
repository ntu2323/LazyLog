#include "rpclib_dl_transport.h"

#include <cstring>

#include "../rpc/common.h"
#include "../rpc/log_entry.h"
#include "../rpc/rpc_factory.h"
#include "../utils/properties.h"
#include "dur_log.h"
#include "glog/logging.h"
#include "rpc/server.h"

namespace lazylog {

RPCLibDurLogTransport::RPCLibDurLogTransport()
    : port_(0), worker_count_(1) {}

RPCLibDurLogTransport::~RPCLibDurLogTransport() = default;

void RPCLibDurLogTransport::Initialize(const Properties &p) {
    std::string server_uri = p.GetProperty(PROP_DL_SVR_URI, PROP_DL_SVR_URI_DEFAULT);
    std::vector<std::string> parts = SeparateValue(server_uri, ':');
    if (parts.size() < 2) throw Exception("dur_log.server_uri must be host:port");
    port_ = static_cast<uint16_t>(std::stoul(parts.back()));
    worker_count_ = std::max(1, std::stoi(p.GetProperty("threadcount", "1")));

    dur_log_ = std::make_unique<DurabilityLog>();
    dur_log_->Initialize(p, nullptr);

    server_ = std::make_unique<rpc::server>(port_);

    server_->bind("AppendEntry", [this](std::string const &req) {
        LogEntry e;
        Deserializer(e, reinterpret_cast<const uint8_t *>(req.data()));
        e.flags = 0;
        uint64_t pri_seq = dur_log_->AppendEntry(e);
        std::string resp(8, '\0');
        *reinterpret_cast<uint64_t *>(resp.data()) = pri_seq;
        return resp;
    });

    server_->bind("OrderEntry", [this](std::string const &req) {
        LogEntry e;
        Deserializer(e, reinterpret_cast<const uint8_t *>(req.data()));
        e.flags = 0;
        uint64_t seq = dur_log_->AppendEntry(e);
        std::string resp(8, '\0');
        *reinterpret_cast<uint64_t *>(resp.data()) = seq;
        return resp;
    });

    server_->bind("GetNumDurEntry", [this]() {
        std::string resp(2 * sizeof(uint64_t) + sizeof(uint16_t), '\0');
        uint8_t *buf = reinterpret_cast<uint8_t *>(resp.data());
        *reinterpret_cast<uint64_t *>(buf) = dur_log_->GetNumDurEntry();
        *reinterpret_cast<uint64_t *>(buf + sizeof(uint64_t)) = dur_log_->GetNumOrderedEntry();
        *reinterpret_cast<uint16_t *>(buf + 2 * sizeof(uint64_t)) = dur_log_->GetView();
        return resp;
    });

    server_->bind("SpecRead", [this](std::string const &req) {
        if (req.size() < sizeof(uint64_t)) return std::string(sizeof(int), '\0');
        uint64_t idx = *reinterpret_cast<const uint64_t *>(req.data());
        LogEntry e;
        int ret_v = dur_log_->SpecReadEntry(idx, e);
        if (ret_v <= 0) {
            std::string resp(sizeof(int), '\0');
            *reinterpret_cast<int *>(&resp[0]) = ret_v;
            return resp;
        }
        std::vector<uint8_t> buf(8192);
        size_t len = Serializer(e, buf.data());
        return std::string(reinterpret_cast<char *>(buf.data()), len);
    });

    server_->bind("FetchUnorderedEntries", [this](std::string const &req) {
        if (req.size() < sizeof(uint32_t)) return std::string();
        uint32_t max_entries_num = *reinterpret_cast<const uint32_t *>(req.data());
        std::vector<LogEntry> unordered_entries;
        dur_log_->FetchUnorderedEntries(unordered_entries, max_entries_num);
        size_t buf_size = 4 + max_entries_num * 2048;
        std::vector<uint8_t> buf(buf_size);
        size_t total = MultiSerializer(unordered_entries, buf.data());
        return std::string(reinterpret_cast<char *>(buf.data()), total);
    });

    server_->bind("DeleteOrderedEntries", [this](std::string const &req) {
        std::vector<LogEntry::ReqID> req_ids;
        ReqIdDeserializer(req_ids, reinterpret_cast<const uint8_t *>(req.data()));
        uint64_t n_del = dur_log_->DelOrderedEntries(req_ids);
        std::string resp(8, '\0');
        *reinterpret_cast<uint64_t *>(resp.data()) = n_del;
        return resp;
    });

#ifdef CORFU
    server_->bind("GetGSN", [this]() {
        std::string resp(8, '\0');
        *reinterpret_cast<uint64_t *>(resp.data()) = dur_log_->GetGSN();
        return resp;
    });
    server_->bind("GetGSNBatch", [this](std::string const &req) {
        if (req.size() < sizeof(uint64_t)) return std::string(8, '\0');
        uint64_t batch_size = *reinterpret_cast<const uint64_t *>(req.data());
        std::string resp(8, '\0');
        *reinterpret_cast<uint64_t *>(resp.data()) = dur_log_->GetGSN(batch_size);
        return resp;
    });
#endif

    server_->async_run(static_cast<size_t>(worker_count_));
    LOG(INFO) << "Durability log rpclib server listening on port " << port_ << " with " << worker_count_ << " workers";
}

void RPCLibDurLogTransport::Finalize() {
    if (server_) {
        server_->stop();
    }
    if (dur_log_) {
        dur_log_->Finalize();
    }
}

const bool registered = RPCFactory::RegisterRPC(
    "durlog_rpclib_svr",
    []() { return std::dynamic_pointer_cast<RPCTransport>(std::make_shared<RPCLibDurLogTransport>()); });

}  // namespace lazylog
