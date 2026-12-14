#include "meshkit/io/stl_importer.hpp"

#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <limits>
#include <optional>
#include <string>
#include <system_error>

namespace meshkit {
namespace {

static_assert(std::endian::native == std::endian::little,
              "Binary STL okuyucu little-endian host varsayar");

constexpr std::size_t kHeaderSize = 80;
constexpr std::size_t kBinaryPrefix = 84;   // 80 baytlık başlık + uint32 üçgen sayısı
constexpr std::size_t kTriangleSize = 50;   // 12 normal + 36 vertex + 2 attribute

constexpr std::uint32_t kMaxTriangles =
    std::numeric_limits<std::uint32_t>::max() / 3;   // vertex indeksleri uint32

std::uint32_t readU32(const char* p) {
    std::uint32_t v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

float readF32(const char* p) {
    float v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

bool isSpace(char c) { return std::isspace(static_cast<unsigned char>(c)) != 0; }

char lower(char c) {
    return static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
}

bool iequals(std::string_view a, std::string_view b) {
    if (a.size() != b.size()) return false;
    for (std::size_t i = 0; i < a.size(); ++i) {
        if (lower(a[i]) != lower(b[i])) return false;
    }
    return true;
}

std::string_view stripBom(std::string_view s) {
    if (s.size() >= 3 && static_cast<unsigned char>(s[0]) == 0xEF &&
        static_cast<unsigned char>(s[1]) == 0xBB && static_cast<unsigned char>(s[2]) == 0xBF) {
        s.remove_prefix(3);
    }
    return s;
}

bool startsWithSolid(std::string_view b) {
    b = stripBom(b);
    std::size_t i = 0;
    while (i < b.size() && isSpace(b[i])) ++i;
    return b.size() - i >= 5 && iequals(b.substr(i, 5), "solid");
}

// ---------------------------------------------------------------- binary ---

Result<TriangleMesh> parseBinary(std::string_view b) {
    const std::uint32_t n = readU32(b.data() + kHeaderSize);
    if (n == 0) return fail(ErrorCode::EmptyMesh, "Binary STL contains 0 triangles");
    if (n > kMaxTriangles) {
        return fail(ErrorCode::UnsupportedFormat,
                    "Binary STL has too many triangles for 32-bit vertex indices: " +
                        std::to_string(n));
    }

    TriangleMesh mesh;
    mesh.vertices.reserve(static_cast<std::size_t>(n) * 3);
    mesh.faces.reserve(n);

    const char* p = b.data() + kBinaryPrefix;
    for (std::uint32_t i = 0; i < n; ++i) {
        p += 12;   // dosyadaki normal atlanır; vertex'lerden yeniden hesaplanacak
        for (int k = 0; k < 3; ++k, p += 12) {
            const float x = readF32(p);
            const float y = readF32(p + 4);
            const float z = readF32(p + 8);
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) {
                return fail(ErrorCode::MalformedFile,
                            "Binary STL triangle " + std::to_string(i + 1) +
                                " has a non-finite coordinate");
            }
            mesh.vertices.emplace_back(static_cast<double>(x), static_cast<double>(y),
                                       static_cast<double>(z));
        }
        p += 2;    // attribute byte count
        const std::uint32_t base = i * 3;
        mesh.faces.push_back({base, base + 1, base + 2});
    }
    return mesh;
}

// ----------------------------------------------------------------- ascii ---

class Tokenizer {
public:
    explicit Tokenizer(std::string_view s) : s_(stripBom(s)) {}

    std::optional<std::string_view> next() {
        while (pos_ < s_.size() && isSpace(s_[pos_])) ++pos_;
        if (pos_ >= s_.size()) return std::nullopt;
        const std::size_t start = pos_;
        while (pos_ < s_.size() && !isSpace(s_[pos_])) ++pos_;
        return s_.substr(start, pos_ - start);
    }

    void skipLine() {
        while (pos_ < s_.size() && s_[pos_] != '\n' && s_[pos_] != '\r') ++pos_;
    }

private:
    std::string_view s_;
    std::size_t pos_ = 0;
};

bool parseDouble(std::string_view tok, double& out) {
    if (!tok.empty() && tok.front() == '+') tok.remove_prefix(1);   // from_chars '+' kabul etmez
    if (tok.empty()) return false;
    const char* end = tok.data() + tok.size();
    auto [ptr, ec] = std::from_chars(tok.data(), end, out);
    return ec == std::errc{} && ptr == end && std::isfinite(out);
}

Result<TriangleMesh> parseAscii(std::string_view b) {
    Tokenizer t(b);
    TriangleMesh mesh;
    mesh.faces.reserve(b.size() / 200 + 1);

    auto bad = [&](const std::string& what) {
        return fail(ErrorCode::MalformedFile,
                    "ASCII STL, facet " + std::to_string(mesh.faces.size() + 1) + ": " + what);
    };

    auto first = t.next();
    if (!first || !iequals(*first, "solid")) {
        return fail(ErrorCode::MalformedFile, "ASCII STL must start with 'solid'");
    }
    t.skipLine();   // solid adı boşluk içerebilir

    auto expect = [&](std::string_view keyword) {
        auto tok = t.next();
        return tok && iequals(*tok, keyword);
    };

    bool sawEndSolid = false;
    while (true) {
        auto tok = t.next();
        if (!tok) break;   // endsolid olmadan biten dosyalar hoş görülür
        if (iequals(*tok, "endsolid")) {
            sawEndSolid = true;
            break;
        }
        if (!iequals(*tok, "facet")) return bad("expected 'facet', found '" + std::string(*tok) + "'");

        if (!expect("normal")) return bad("expected 'normal'");
        for (int k = 0; k < 3; ++k) {
            if (!t.next()) return bad("unexpected end of file in normal");   // değer doğrulanmaz
        }
        if (!expect("outer") || !expect("loop")) return bad("expected 'outer loop'");

        if (mesh.vertices.size() > std::numeric_limits<std::uint32_t>::max() - 3) {
            return fail(ErrorCode::UnsupportedFormat, "Too many vertices for 32-bit indices");
        }
        const auto base = static_cast<std::uint32_t>(mesh.vertices.size());
        for (int k = 0; k < 3; ++k) {
            if (!expect("vertex")) return bad("expected 'vertex'");
            double c[3];
            for (double& v : c) {
                auto num = t.next();
                if (!num || !parseDouble(*num, v)) {
                    return bad("invalid or non-finite vertex coordinate");
                }
            }
            mesh.vertices.emplace_back(c[0], c[1], c[2]);
        }
        if (!expect("endloop") || !expect("endfacet")) return bad("expected 'endloop endfacet'");
        mesh.faces.push_back({base, base + 1, base + 2});
    }

    if (mesh.faces.empty()) {
        if (sawEndSolid) return fail(ErrorCode::EmptyMesh, "ASCII STL contains no facets");
        return fail(ErrorCode::MalformedFile, "ASCII STL: no facets found");
    }
    return mesh;
}

} // namespace

// ---------------------------------------------------------------- public ---

Result<StlFormat> detectStlFormat(std::string_view bytes) {
    if (bytes.size() >= kBinaryPrefix) {
        const std::uint64_t n = readU32(bytes.data() + kHeaderSize);
        if (bytes.size() == kBinaryPrefix + n * kTriangleSize) return StlFormat::Binary;
    }
    if (startsWithSolid(bytes)) return StlFormat::Ascii;
    return fail(ErrorCode::MalformedFile,
                "Not a valid STL: size does not match a binary STL and no 'solid' header "
                "(truncated or corrupt file?)");
}

Result<TriangleMesh> parseStl(std::string_view bytes) {
    auto format = detectStlFormat(bytes);
    if (!format) return tl::unexpected(format.error());
    return *format == StlFormat::Binary ? parseBinary(bytes) : parseAscii(bytes);
}

Result<TriangleMesh> loadStl(const std::filesystem::path& path) {
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        return fail(ErrorCode::FileNotFound, "File not found: " + path.string());
    }
    if (!std::filesystem::is_regular_file(path, ec)) {
        return fail(ErrorCode::FileReadFailed, "Not a regular file: " + path.string());
    }

    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return fail(ErrorCode::FileReadFailed, "Cannot open file: " + path.string());

    const std::streamsize size = file.tellg();
    if (size < 0) return fail(ErrorCode::FileReadFailed, "Cannot determine file size: " + path.string());
    file.seekg(0, std::ios::beg);

    std::string bytes(static_cast<std::size_t>(size), '\0');
    if (size > 0 && !file.read(bytes.data(), size)) {
        return fail(ErrorCode::FileReadFailed, "Read error: " + path.string());
    }
    return parseStl(bytes);
}

} // namespace meshkit
