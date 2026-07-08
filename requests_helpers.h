#pragma once
#pragma once
// ─────────────────────────────────────────────────────────────────────────────
// Shared helpers for AvailableRequests() — reimplemented in the new
// json::/HttpClient style (no dependency on the old Session/do_post/call_kw
// machinery).
// ─────────────────────────────────────────────────────────────────────────────
#include <string>
#include <vector>
#include <random>
#include <mutex>
#include <atomic>
#include <sstream>
#include "json.h"

using json = nlohmann::json;
using std::string;
using std::wstring;

// ── NOTE ─────────────────────────────────────────────────────────────────────
// This assumes HttpClient exposes both:
//     HttpResult Post(std::wstring path, std::string body, std::wstring extraHeaders);
//     HttpResult Get (std::wstring path, std::wstring extraHeaders);
// and HttpResult exposes at minimum:
//     bool        Success;   // transport-level success (2xx, connected, etc.)
//     std::string Body;      // raw response body
//     size_t      BytesTransferred; // optional, used for download metrics
// If your actual HttpResult/HttpClient differ, only this block plus
// DoPost/DoGet below need to change — everything else is written against
// those two functions.
// ─────────────────────────────────────────────────────────────────────────────

// ── Seed configuration (equivalent to old g_cfg) ────────────────────────────
struct SeedConfig {
    int seed_product_id = 1;
    int seed_location_src = 8;   // e.g. WH/Stock
    int seed_location_dst = 5;   // e.g. Customers
    int seed_picking_type_int = 5;   // internal transfer picking type
    int seed_picking_type_in = 1;   // receipts picking type
    int seed_wc_id = 1;
    int seed_bom_id = 1;
};

// ── RNG helpers (thread-safe, one RNG per thread) ───────────────────────────
inline std::mt19937& RngLocal() {
    thread_local std::mt19937 gen(std::random_device{}());
    return gen;
}

inline int Rnd(int lo, int hi) {
    std::uniform_int_distribution<int> dist(lo, hi);
    return dist(RngLocal());
}

inline string RndStr(const string& prefix) {
    static const char charset[] = "abcdefghijklmnopqrstuvwxyz0123456789";
    std::uniform_int_distribution<int> dist(0, (int)sizeof(charset) - 2);
    string s = prefix + "_";
    for (int i = 0; i < 8; ++i) s += charset[dist(RngLocal())];
    return s;
}

// json_esc is no longer needed as a separate step: nlohmann::json handles
// escaping automatically whenever you assign a std::string into a json value.
// (Kept as a thin no-op wrapper only so ported code that called json_esc(x)
// still compiles if you left any calls in place.)
inline const string& JsonEsc(const string& s) { return s; }

// ── Thread-safe pool of attachment ids for filestore download scenarios ─────
class AttachmentPool {
public:
    void Push(int id) {
        std::lock_guard<std::mutex> lock(mu_);
        ids_.push_back(id);
        if (ids_.size() > 500) ids_.erase(ids_.begin()); // cap growth
    }
    int Pick() const {
        std::lock_guard<std::mutex> lock(mu_);
        if (ids_.empty()) return -1;
        return ids_[Rnd(0, (int)ids_.size() - 1)];
    }
private:
    mutable std::mutex mu_;
    std::vector<int> ids_;
};

inline AttachmentPool& DlPool() {
    static AttachmentPool pool;
    return pool;
}

// ── Simple byte counters (equivalent to old g_met) ──────────────────────────
struct FilestoreMetrics {
    std::atomic<uint64_t> bytes_uploaded{ 0 };
    std::atomic<uint64_t> bytes_downloaded{ 0 };
};
inline FilestoreMetrics& FsMetrics() {
    static FilestoreMetrics m;
    return m;
}

// ── execute_kw JSON-RPC payload builder ─────────────────────────────────────
// Mirrors the old call_kw() but returns an nlohmann::json object instead of a
// hand-built string, so all escaping is automatic and correct.
inline json CallKw(const string& db, int uid, const string& password,
    const string& model, const string& method,
    const json& args, const json& kwargs = json::object()) {
    return json{
        {"jsonrpc", "2.0"},
        {"method", "call"},
        {"params", {
            {"service", "object"},
            {"method", "execute_kw"},
            {"args", json::array({ db, uid, password, model, method, args, kwargs })}
        }}
    };
}

// search_read helper — equivalent to old SR()/SR_F()
inline json SearchReadPayload(const string& db, int uid, const string& password,
    const string& model, const string& fieldsCsv, int limit,
    const json& domain = json::array()) {
    std::vector<string> fields;
    std::stringstream ss(fieldsCsv);
    string f;
    while (std::getline(ss, f, ',')) fields.push_back(f);

    json args = json::array({ domain, fields });
    json kwargs = { {"limit", limit} };
    return CallKw(db, uid, password, model, "search_read", args, kwargs);
}

// ── Response inspection ──────────────────────────────────────────────────────
// Odoo's /jsonrpc endpoint returns HTTP 200 even for logical/RPC errors, so
// transport success (HttpResult.Success) is not enough — we must also check
// for a top-level "error" key in the parsed body.
inline bool RpcOk(const string& body) {
    try {
        auto j = json::parse(body, nullptr, false);
        if (j.is_discarded()) return false;
        return !j.contains("error");
    }
    catch (...) {
        return false;
    }
}

// Extract the new record id from a create() response, e.g. {"result": 42}
inline int ParseCreatedId(const string& body) {
    try {
        auto j = json::parse(body, nullptr, false);
        if (j.is_discarded() || !j.contains("result")) return -1;
        auto& r = j["result"];
        if (r.is_number_integer()) return r.get<int>();
        // Some calls (rare) may wrap the id in an array
        if (r.is_array() && !r.empty() && r[0].is_number_integer())
            return r[0].get<int>();
        return -1;
    }
    catch (...) {
        return -1;
    }
}

// Extract the first record's "id" field out of a search_read response, e.g.
// {"result": [{"id": 7, ...}]}
inline int ParseFirstId(const string& body) {
    try {
        auto j = json::parse(body, nullptr, false);
        if (j.is_discarded() || !j.contains("result")) return -1;
        auto& r = j["result"];
        if (r.is_array() && !r.empty() && r[0].contains("id"))
            return r[0]["id"].get<int>();
        return -1;
    }
    catch (...) {
        return -1;
    }
}

// ── Small base64 payload bank for filestore scenarios ───────────────────────
// (Same idea as old FilestorePayloads/g_fs_payloads — precomputed once.)
struct FilestorePayloads {
    string small_b64;   // ~10 KB
    string medium_b64;  // ~256 KB
    string large_b64;   // ~1 MB
    static const string PDF_B64; // minimal real PDF, defined in .cpp

    static FilestorePayloads& Get() {
        static FilestorePayloads p = [] {
            FilestorePayloads out;
            auto makeB64Blob = [](size_t rawBytes) -> string {
                static const char tbl[] =
                    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
                std::vector<unsigned char> raw(rawBytes);
                std::mt19937 gen(12345); // fixed seed: payload content doesn't matter
                std::uniform_int_distribution<int> dist(0, 255);
                for (auto& b : raw) b = (unsigned char)dist(gen);

                string out64;
                out64.reserve(((rawBytes + 2) / 3) * 4);
                size_t i = 0;
                for (; i + 3 <= rawBytes; i += 3) {
                    unsigned int n = (raw[i] << 16) | (raw[i + 1] << 8) | raw[i + 2];
                    out64 += tbl[(n >> 18) & 0x3F];
                    out64 += tbl[(n >> 12) & 0x3F];
                    out64 += tbl[(n >> 6) & 0x3F];
                    out64 += tbl[n & 0x3F];
                }
                size_t rem = rawBytes - i;
                if (rem == 1) {
                    unsigned int n = raw[i] << 16;
                    out64 += tbl[(n >> 18) & 0x3F];
                    out64 += tbl[(n >> 12) & 0x3F];
                    out64 += "==";
                }
                else if (rem == 2) {
                    unsigned int n = (raw[i] << 16) | (raw[i + 1] << 8);
                    out64 += tbl[(n >> 18) & 0x3F];
                    out64 += tbl[(n >> 12) & 0x3F];
                    out64 += tbl[(n >> 6) & 0x3F];
                    out64 += "=";
                }
                return out64;
                };
            out.small_b64 = makeB64Blob(10 * 1024);
            out.medium_b64 = makeB64Blob(256 * 1024);
            out.large_b64 = makeB64Blob(1024 * 1024);
            return out;
            }();
        return p;
    }
};

// Minimal valid one-page PDF, base64-encoded, ~700 bytes raw.
inline const string FilestorePayloads::PDF_B64 =
"JVBERi0xLjQKMSAwIG9iago8PC9UeXBlIC9DYXRhbG9nIC9QYWdlcyAyIDAgUj4+CmVuZG9iagoy"
"IDAgb2JqCjw8L1R5cGUgL1BhZ2VzIC9LaWRzIFszIDAgUl0gL0NvdW50IDE+PgplbmRvYmoKMyAw"
"IG9iago8PC9UeXBlIC9QYWdlIC9QYXJlbnQgMiAwIFIgL01lZGlhQm94IFswIDAgMjAwIDIwMF0g"
"L0NvbnRlbnRzIDQgMCBSIC9SZXNvdXJjZXMgPDwvRm9udCA8PC9GMSA1IDAgUj4+Pj4+PgplbmRv"
"YmoKNCAwIG9iago8PC9MZW5ndGggNDQ+PgpzdHJlYW0KQlQgL0YxIDI0IFRmIDcyIDEwMCBUZCAo"
"TG9hZFRlc3QpIFRqIEVUCmVuZHN0cmVhbQplbmRvYmoKNSAwIG9iago8PC9UeXBlIC9Gb250IC9T"
"dWJ0eXBlIC9UeXBlMSAvQmFzZUZvbnQgL0hlbHZldGljYT4+CmVuZG9iagp4cmVmCjAgNgowMDAw"
"MDAwMDAwIDY1NTM1IGYgCnRyYWlsZXIKPDwvU2l6ZSA2IC9Sb290IDEgMCBSPj4Kc3RhcnR4cmVm"
"CjAKJSVFT0Y=";

// ── Attachment create() body builder (equivalent to old make_attachment_create) ─
inline json MakeAttachmentCreate(const string& db, int uid, const string& password,
    const string& name, const string& mimetype, const string& b64Data) {
    json vals = {
        {"name", name},
        {"datas", b64Data},
        {"mimetype", mimetype},
        {"type", "binary"}
    };
    return CallKw(db, uid, password, "ir.attachment", "create", json::array({ json::array({vals}) }));
}

// raw (unencoded) size estimate for a base64 blob, used for byte metrics
inline size_t Base64RawSize(const string& b64) {
    size_t len = b64.size();
    size_t pad = 0;
    if (len >= 1 && b64[len - 1] == '=') pad++;
    if (len >= 2 && b64[len - 2] == '=') pad++;
    return (len / 4) * 3 - pad;
}