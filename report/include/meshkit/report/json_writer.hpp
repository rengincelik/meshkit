#pragma once
// Report -> JSON. Yalnızca standart kütüphane kullanır, mesh koduna bağımlı değildir; solver da
// aynı başlığı bağlayıp kendi Report'unu aynı biçimde yazabilir.
//
// Şema (schemaVersion 1):
//   {
//     "schemaVersion": 1,
//     "generator": "meshcheck 0.1.0",        // boşsa alan hiç yazılmaz
//     "subject": "model.stl",
//     "unitNote": "...",
//     "results": [
//       { "analysisName": "...", "status": "passed|warnings|failed|cancelled|not_run",
//         "elapsedSeconds": 0.001,
//         "metrics": [ { "name": "...", "value": 1.5, "unit": "..." } ],
//         "issues":  [ { "code": "...", "severity": "info|warning|error", "message": "...",
//                        "location": { "kind": "none|vertex|edge|face", "indices": [1, 2] } } ] }
//     ]
//   }
// Sayılar en kısa gidiş-dönüş (round-trip) biçiminde yazılır: okuyunca aynı double geri gelir.
// NaN ve sonsuz JSON'da yoktur, "null" yazılır. Geçersiz UTF-8 baytları U+FFFD olur.

#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

#include "meshkit/report/analysis_result.hpp"

namespace meshkit {

struct JsonOptions {
    bool pretty = true;   // false: tek satır, boşluksuz
};

namespace json_detail {

// Çıktıyı sırayla üreten küçük bir yazıcı. Virgül, girinti ve "key": ayrımını tek yerde tutar.
class Builder {
public:
    explicit Builder(bool pretty) : pretty_(pretty) {}

    void beginObject() { open('{'); }
    void endObject() { close('}'); }
    void beginArray() { open('['); }
    void endArray() { close(']'); }

    void key(std::string_view k) {
        separator();
        appendString(k);
        out_ += pretty_ ? ": " : ":";
        afterKey_ = true;
    }

    void value(std::string_view s) { beforeValue(); appendString(s); }
    void value(const char* s) { value(std::string_view(s)); }
    void value(double d) {
        beforeValue();
        if (!std::isfinite(d)) {
            out_ += "null";
            return;
        }
        char buf[64];
        auto r = std::to_chars(buf, buf + sizeof buf, d);
        out_.append(buf, r.ptr);
    }
    void value(std::uint64_t n) {
        beforeValue();
        char buf[32];
        auto r = std::to_chars(buf, buf + sizeof buf, n);
        out_.append(buf, r.ptr);
    }
    void value(int n) { value(static_cast<double>(n)); }

    std::string take() {
        if (pretty_) out_ += '\n';
        return std::move(out_);
    }

private:
    struct Frame {
        bool empty = true;
    };

    // Bir elemanın (ya da key'in) önüne virgül ve satır başı koyar.
    void separator() {
        if (stack_.empty()) return;
        if (!stack_.back().empty) out_ += ',';
        stack_.back().empty = false;
        newline(stack_.size());
    }

    void beforeValue() {
        if (afterKey_) {
            afterKey_ = false;
            return;
        }
        separator();
    }

    void open(char c) {
        beforeValue();
        out_ += c;
        stack_.push_back({});
    }

    void close(char c) {
        const bool wasEmpty = stack_.back().empty;
        stack_.pop_back();
        if (!wasEmpty) newline(stack_.size());
        out_ += c;
    }

    void newline(std::size_t depth) {
        if (!pretty_) return;
        out_ += '\n';
        out_.append(depth * 2, ' ');
    }

    static void appendHex4(std::string& out, unsigned v) {
        static const char* hex = "0123456789abcdef";
        out += "\\u";
        for (int shift = 12; shift >= 0; shift -= 4) out += hex[(v >> shift) & 0xF];
    }

    // s[i]'den başlayan geçerli bir UTF-8 dizisinin bayt uzunluğu; geçersizse 0.
    // Aşırı uzun kodlamaları, vekil (surrogate) çiftlerini ve U+10FFFF üstünü reddeder.
    static std::size_t utf8Length(std::string_view s, std::size_t i) {
        const auto b0 = static_cast<unsigned char>(s[i]);
        auto cont = [&](std::size_t k) {
            return i + k < s.size() && (static_cast<unsigned char>(s[i + k]) & 0xC0) == 0x80;
        };
        if (b0 < 0x80) return 1;
        if (b0 >= 0xC2 && b0 <= 0xDF) return cont(1) ? 2 : 0;
        if (b0 >= 0xE0 && b0 <= 0xEF) {
            if (!cont(1) || !cont(2)) return 0;
            const auto b1 = static_cast<unsigned char>(s[i + 1]);
            if (b0 == 0xE0 && b1 < 0xA0) return 0;   // aşırı uzun
            if (b0 == 0xED && b1 > 0x9F) return 0;   // U+D800..U+DFFF
            return 3;
        }
        if (b0 >= 0xF0 && b0 <= 0xF4) {
            if (!cont(1) || !cont(2) || !cont(3)) return 0;
            const auto b1 = static_cast<unsigned char>(s[i + 1]);
            if (b0 == 0xF0 && b1 < 0x90) return 0;   // aşırı uzun
            if (b0 == 0xF4 && b1 > 0x8F) return 0;   // > U+10FFFF
            return 4;
        }
        return 0;
    }

    void appendString(std::string_view s) {
        out_ += '"';
        for (std::size_t i = 0; i < s.size();) {
            const auto c = static_cast<unsigned char>(s[i]);
            switch (c) {
                case '"': out_ += "\\\""; ++i; continue;
                case '\\': out_ += "\\\\"; ++i; continue;
                case '\n': out_ += "\\n"; ++i; continue;
                case '\r': out_ += "\\r"; ++i; continue;
                case '\t': out_ += "\\t"; ++i; continue;
                case '\b': out_ += "\\b"; ++i; continue;
                case '\f': out_ += "\\f"; ++i; continue;
                default: break;
            }
            if (c < 0x20) {
                appendHex4(out_, c);
                ++i;
                continue;
            }
            const std::size_t len = utf8Length(s, i);
            if (len == 0) {
                out_ += "\\ufffd";   // geçersiz bayt: tek baytı atla, devam et
                ++i;
            } else {
                out_.append(s.data() + i, len);
                i += len;
            }
        }
        out_ += '"';
    }

    bool pretty_;
    bool afterKey_ = false;
    std::string out_;
    std::vector<Frame> stack_;
};

inline const char* severityName(Severity s) {
    switch (s) {
        case Severity::Info: return "info";
        case Severity::Warning: return "warning";
        case Severity::Error: return "error";
    }
    return "info";
}

inline const char* statusName(AnalysisStatus s) {
    switch (s) {
        case AnalysisStatus::NotRun: return "not_run";
        case AnalysisStatus::Passed: return "passed";
        case AnalysisStatus::Warnings: return "warnings";
        case AnalysisStatus::Failed: return "failed";
        case AnalysisStatus::Cancelled: return "cancelled";
    }
    return "not_run";
}

inline const char* locationKindName(IssueLocation::Kind k) {
    switch (k) {
        case IssueLocation::Kind::None: return "none";
        case IssueLocation::Kind::Vertex: return "vertex";
        case IssueLocation::Kind::Edge: return "edge";
        case IssueLocation::Kind::Face: return "face";
    }
    return "none";
}

} // namespace json_detail

inline std::string toJson(const Report& report, JsonOptions options = {}) {
    using namespace json_detail;
    Builder b(options.pretty);

    b.beginObject();
    b.key("schemaVersion");
    b.value(report.schemaVersion);
    if (!report.generator.empty()) {
        b.key("generator");
        b.value(report.generator);
    }
    b.key("subject");
    b.value(report.subject);
    b.key("unitNote");
    b.value(report.unitNote);

    b.key("results");
    b.beginArray();
    for (const auto& r : report.results) {
        b.beginObject();
        b.key("analysisName");
        b.value(r.analysisName);
        b.key("status");
        b.value(statusName(r.status));
        b.key("elapsedSeconds");
        b.value(r.elapsedSeconds);

        b.key("metrics");
        b.beginArray();
        for (const auto& m : r.metrics) {
            b.beginObject();
            b.key("name");
            b.value(m.name);
            b.key("value");
            b.value(m.value);
            b.key("unit");
            b.value(m.unit);
            b.endObject();
        }
        b.endArray();

        b.key("issues");
        b.beginArray();
        for (const auto& i : r.issues) {
            b.beginObject();
            b.key("code");
            b.value(i.code);
            b.key("severity");
            b.value(severityName(i.severity));
            b.key("message");
            b.value(i.message);
            b.key("location");
            b.beginObject();
            b.key("kind");
            b.value(locationKindName(i.location.kind));
            b.key("indices");
            b.beginArray();
            for (std::uint32_t idx : i.location.indices) b.value(static_cast<std::uint64_t>(idx));
            b.endArray();
            b.endObject();
            b.endObject();
        }
        b.endArray();

        b.endObject();
    }
    b.endArray();
    b.endObject();

    return b.take();
}

inline void writeJson(std::ostream& out, const Report& report, JsonOptions options = {}) {
    out << toJson(report, options);
}

} // namespace meshkit
