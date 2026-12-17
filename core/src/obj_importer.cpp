#include "meshkit/io/obj_importer.hpp"

#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <vector>

#include "io_util.hpp"

namespace meshkit {
namespace {

using io::isSpace;
using io::parseDouble;

constexpr std::size_t kMaxVertices = std::numeric_limits<std::uint32_t>::max();

// Bir satırı boşluk/tab ile token'lara böler. Tek bir nesne yeniden kullanılır.
class Tokens {
public:
    void split(std::string_view line) {
        tokens_.clear();
        std::size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && isSpace(line[i])) ++i;
            const std::size_t start = i;
            while (i < line.size() && !isSpace(line[i])) ++i;
            if (i > start) tokens_.push_back(line.substr(start, i - start));
        }
    }
    std::size_t size() const { return tokens_.size(); }
    std::string_view operator[](std::size_t i) const { return tokens_[i]; }

private:
    std::vector<std::string_view> tokens_;
};

// `3`, `3/1`, `3//2`, `3/1/2` ya da `-1/-1/-1` biçimindeki köşe başvurusunun vertex indeksi.
bool parseVertexRef(std::string_view ref, long long& index) {
    const std::size_t slash = ref.find('/');
    std::string_view num = ref.substr(0, slash);
    if (!num.empty() && num.front() == '+') num.remove_prefix(1);
    if (num.empty()) return false;
    auto [ptr, ec] = std::from_chars(num.data(), num.data() + num.size(), index);
    return ec == std::errc{} && ptr == num.data() + num.size();
}

} // namespace

Result<TriangleMesh> parseObj(std::string_view text) {
    text = io::stripBom(text);

    TriangleMesh mesh;
    std::size_t vertexLines = 0;
    std::size_t faceLines = 0;

    // Pozitif indekslerin en büyüğü ve onu içeren satır: dosya sonunda aralık kontrolü için.
    long long maxPositive = 0;
    std::size_t maxPositiveLine = 0;

    Tokens tok;
    std::string joined;   // yalnızca `\` ile birleştirilen satırlar için
    std::vector<std::uint32_t> refs;

    auto bad = [](std::size_t line, const std::string& what) {
        return fail(ErrorCode::MalformedFile, "OBJ, line " + std::to_string(line) + ": " + what);
    };

    std::size_t pos = 0;
    std::size_t lineNo = 0;
    while (pos < text.size()) {
        // Bir mantıksal satırı oku: sonu `\` olan fiziksel satırlar bir sonrakiyle birleşir.
        const std::size_t firstLine = lineNo + 1;
        std::string_view line;
        bool continued = false;
        joined.clear();
        while (true) {
            const std::size_t end = text.find('\n', pos);
            std::string_view physical = text.substr(pos, end == std::string_view::npos ? end : end - pos);
            pos = end == std::string_view::npos ? text.size() : end + 1;
            ++lineNo;

            while (!physical.empty() && (physical.back() == '\r' || isSpace(physical.back()))) {
                physical.remove_suffix(1);
            }
            // Sondaki `\` her durumda atılır; bir sonraki satırla yalnızca satır varsa birleşir.
            const bool backslash = !physical.empty() && physical.back() == '\\';
            if (backslash) physical.remove_suffix(1);
            const bool cont = backslash && pos < text.size();

            if (!continued && !cont) {
                line = physical;
                break;
            }
            continued = true;
            joined.append(physical);
            joined.push_back(' ');
            if (!cont) {
                line = joined;
                break;
            }
        }

        if (const std::size_t hash = line.find('#'); hash != std::string_view::npos) {
            line = line.substr(0, hash);
        }

        tok.split(line);
        if (tok.size() == 0) continue;
        const std::string_view key = tok[0];

        if (key == "v") {
            ++vertexLines;
            if (tok.size() < 4) return bad(firstLine, "vertex needs 3 coordinates");
            double c[3];
            for (std::size_t k = 0; k < 3; ++k) {
                if (!parseDouble(tok[k + 1], c[k])) {
                    return bad(firstLine, "invalid or non-finite vertex coordinate '" +
                                              std::string(tok[k + 1]) + "'");
                }
            }
            if (mesh.vertices.size() >= kMaxVertices) {
                return fail(ErrorCode::UnsupportedFormat,
                            "OBJ has too many vertices for 32-bit indices");
            }
            mesh.vertices.emplace_back(c[0], c[1], c[2]);
        } else if (key == "f") {
            ++faceLines;
            if (tok.size() < 4) return bad(firstLine, "face needs at least 3 vertices");

            refs.clear();
            const auto vertexCount = static_cast<long long>(mesh.vertices.size());
            for (std::size_t k = 1; k < tok.size(); ++k) {
                long long idx = 0;
                if (!parseVertexRef(tok[k], idx)) {
                    return bad(firstLine, "invalid vertex reference '" + std::string(tok[k]) + "'");
                }
                if (idx == 0) return bad(firstLine, "vertex index 0 is invalid (indices start at 1)");
                if (idx < 0) {
                    // Göreli: yüzün yazıldığı andaki vertex sayısına göre.
                    if (-idx > vertexCount) {
                        return bad(firstLine, "relative vertex index " + std::to_string(idx) +
                                                  " reaches before the first vertex (" +
                                                  std::to_string(vertexCount) + " defined so far)");
                    }
                    refs.push_back(static_cast<std::uint32_t>(vertexCount + idx));
                } else {
                    if (idx > static_cast<long long>(kMaxVertices)) {
                        return bad(firstLine, "vertex index " + std::to_string(idx) + " is too large");
                    }
                    if (idx > maxPositive) {
                        maxPositive = idx;
                        maxPositiveLine = firstLine;
                    }
                    refs.push_back(static_cast<std::uint32_t>(idx - 1));
                }
            }

            // Fan: dışbükey çokgende (v0, vi, vi+1) dönüş yönünü korur.
            for (std::size_t k = 1; k + 1 < refs.size(); ++k) {
                mesh.faces.push_back({refs[0], refs[k], refs[k + 1]});
            }
        }
        // Başka her anahtar kelime (vt, vn, g, o, s, usemtl, mtllib, l, p, ...) yok sayılır.
    }

    if (maxPositive > static_cast<long long>(mesh.vertices.size())) {
        return bad(maxPositiveLine, "vertex index " + std::to_string(maxPositive) + " is out of range (" +
                                        std::to_string(mesh.vertices.size()) + " vertices defined)");
    }
    if (vertexLines == 0 && faceLines == 0) {
        return fail(ErrorCode::MalformedFile, "OBJ: no 'v' or 'f' lines found (not an OBJ file?)");
    }
    if (mesh.faces.empty()) return fail(ErrorCode::EmptyMesh, "OBJ contains no faces");
    return mesh;
}

Result<TriangleMesh> loadObj(const std::filesystem::path& path) {
    auto bytes = io::readFileBytes(path);
    if (!bytes) return tl::unexpected(bytes.error());
    return parseObj(*bytes);
}

} // namespace meshkit
