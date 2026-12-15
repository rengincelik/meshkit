#include "meshkit/mesh/topology.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>

namespace meshkit {
namespace {

constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

struct CellKey {
    std::int64_t x, y, z;
    bool operator==(const CellKey&) const = default;
};

struct CellHash {
    std::size_t operator()(const CellKey& k) const noexcept {
        std::uint64_t h = static_cast<std::uint64_t>(k.x) * 0x9E3779B97F4A7C15ULL;
        h ^= h >> 32;
        h += static_cast<std::uint64_t>(k.y) * 0xC2B2AE3D27D4EB4FULL;
        h ^= h >> 29;
        h += static_cast<std::uint64_t>(k.z) * 0x165667B19E3779F9ULL;
        h ^= h >> 32;
        h *= 0xD6E8FEB86659FD93ULL;
        h ^= h >> 32;
        return static_cast<std::size_t>(h);
    }
};

std::int64_t cellOf(double v, double cell) {
    return static_cast<std::int64_t>(std::floor(v / cell));
}

struct EdgeSlot {
    std::uint64_t key;    // (min << 32) | max
    std::uint32_t slot;   // face * 3 + k
};

bool finite3(const Vec3d& v) { return std::isfinite(v.x) && std::isfinite(v.y) && std::isfinite(v.z); }

} // namespace

Result<MeshTopology> buildTopology(const TriangleMesh& mesh, double relTolerance,
                                   std::stop_token stop) {
    const std::size_t nRaw = mesh.vertices.size();
    const std::size_t nFaces = mesh.faces.size();

    if (nRaw == 0 || nFaces == 0) return fail(ErrorCode::EmptyMesh, "Mesh has no geometry");
    if (!std::isfinite(relTolerance) || relTolerance < 0.0) {
        return fail(ErrorCode::Internal, "Weld tolerance must be a finite, non-negative number");
    }
    constexpr std::size_t kMax = std::numeric_limits<std::uint32_t>::max();
    if (nRaw > kMax || nFaces > kMax / 3) {
        return fail(ErrorCode::UnsupportedFormat, "Mesh is too large for 32-bit indices");
    }

    for (std::size_t f = 0; f < nFaces; ++f) {
        for (std::uint32_t idx : mesh.faces[f]) {
            if (idx >= nRaw) {
                return fail(ErrorCode::MalformedFile,
                            "Face " + std::to_string(f) + " references vertex " +
                                std::to_string(idx) + " but the mesh has " +
                                std::to_string(nRaw) + " vertices");
            }
        }
    }

    // --- bbox -> ölçeğe bağlı tolerans ---
    Vec3d lo = mesh.vertices[0], hi = mesh.vertices[0];
    for (const Vec3d& v : mesh.vertices) {
        if (!finite3(v)) return fail(ErrorCode::MalformedFile, "Mesh contains a non-finite coordinate");
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }
    const double diagonal = norm(hi - lo);
    const double tol = relTolerance * diagonal;
    const double tol2 = tol * tol;

    // Hücre boyutu tolerans yarıçapından çok büyük seçilir: komşu hücre taraması
    // genelde tek hücreye iner. Alt sınır, hücre indeksinin int64 taşmasını önler.
    double cell = std::max(16.0 * tol, diagonal * 1e-12);
    if (!(cell > 0.0)) cell = 1.0;   // tüm vertex'ler aynı noktada

    MeshTopology topo;
    topo.weldTolerance = tol;
    topo.weldedIndex.resize(nRaw);
    topo.representative.reserve(nRaw / 2 + 16);

    // --- welding: uzamsal hash grid ---
    {
        std::unordered_map<CellKey, std::uint32_t, CellHash> cells;   // hücre -> zincir başı
        cells.reserve(nRaw / 2 + 16);
        std::vector<std::uint32_t> next;                              // zincir: birleşik vertex -> sonraki
        next.reserve(nRaw / 2 + 16);

        for (std::size_t i = 0; i < nRaw; ++i) {
            if ((i & 0xFFFFu) == 0 && stop.stop_requested()) {
                return fail(ErrorCode::Cancelled, "Topology build cancelled");
            }
            const Vec3d& p = mesh.vertices[i];

            const CellKey a{cellOf(p.x - tol - lo.x, cell), cellOf(p.y - tol - lo.y, cell),
                            cellOf(p.z - tol - lo.z, cell)};
            const CellKey b{cellOf(p.x + tol - lo.x, cell), cellOf(p.y + tol - lo.y, cell),
                            cellOf(p.z + tol - lo.z, cell)};

            std::uint32_t best = kNone;
            double bestD2 = std::numeric_limits<double>::infinity();
            for (std::int64_t cx = a.x; cx <= b.x; ++cx) {
                for (std::int64_t cy = a.y; cy <= b.y; ++cy) {
                    for (std::int64_t cz = a.z; cz <= b.z; ++cz) {
                        auto it = cells.find(CellKey{cx, cy, cz});
                        if (it == cells.end()) continue;
                        for (std::uint32_t w = it->second; w != kNone; w = next[w]) {
                            const Vec3d d = mesh.vertices[topo.representative[w]] - p;
                            const double d2 = dot(d, d);
                            if (d2 <= tol2 && (d2 < bestD2 || (d2 == bestD2 && w < best))) {
                                best = w;
                                bestD2 = d2;
                            }
                        }
                    }
                }
            }

            if (best != kNone) {
                topo.weldedIndex[i] = best;
            } else {
                const auto w = static_cast<std::uint32_t>(topo.representative.size());
                topo.representative.push_back(static_cast<std::uint32_t>(i));
                next.push_back(kNone);
                topo.weldedIndex[i] = w;
                const CellKey own{cellOf(p.x - lo.x, cell), cellOf(p.y - lo.y, cell),
                                  cellOf(p.z - lo.z, cell)};
                auto [it, inserted] = cells.try_emplace(own, w);
                if (!inserted) {
                    next[w] = it->second;
                    it->second = w;
                }
            }
        }
    }

    // --- yüzleri birleşik indekslere çevir, kenar kullanımlarını topla ---
    topo.faces.resize(nFaces);
    topo.faceEdges.assign(nFaces, {MeshTopology::kInvalidEdge, MeshTopology::kInvalidEdge,
                                   MeshTopology::kInvalidEdge});
    std::vector<EdgeSlot> slots;
    slots.reserve(nFaces * 3);

    for (std::size_t f = 0; f < nFaces; ++f) {
        const auto& rf = mesh.faces[f];
        const std::array<std::uint32_t, 3> wf{topo.weldedIndex[rf[0]], topo.weldedIndex[rf[1]],
                                              topo.weldedIndex[rf[2]]};
        topo.faces[f] = wf;
        if (wf[0] == wf[1] || wf[1] == wf[2] || wf[0] == wf[2]) continue;   // çökmüş yüz

        for (std::uint32_t k = 0; k < 3; ++k) {
            const std::uint32_t u = wf[k], w = wf[(k + 1) % 3];
            const std::uint64_t key = (static_cast<std::uint64_t>(std::min(u, w)) << 32) |
                                      std::max(u, w);
            slots.push_back({key, static_cast<std::uint32_t>(f * 3 + k)});
        }
    }

    if (stop.stop_requested()) return fail(ErrorCode::Cancelled, "Topology build cancelled");

    std::sort(slots.begin(), slots.end(), [](const EdgeSlot& l, const EdgeSlot& r) {
        return l.key != r.key ? l.key < r.key : l.slot < r.slot;
    });

    // --- sıralı kullanımlardan CSR kenar tablosu ---
    topo.edgeUses.reserve(slots.size());
    for (std::size_t i = 0; i < slots.size(); ++i) {
        if (i == 0 || slots[i].key != slots[i - 1].key) {
            topo.edgeUseOffsets.push_back(static_cast<std::uint32_t>(i));
            topo.edges.push_back({static_cast<std::uint32_t>(slots[i].key >> 32),
                                  static_cast<std::uint32_t>(slots[i].key & 0xFFFFFFFFu)});
        }
        const std::uint32_t face = slots[i].slot / 3;
        const std::uint32_t k = slots[i].slot % 3;
        const auto& wf = topo.faces[face];
        topo.edgeUses.push_back({face, wf[k] < wf[(k + 1) % 3]});
        topo.faceEdges[face][k] = static_cast<std::uint32_t>(topo.edges.size() - 1);
    }
    topo.edgeUseOffsets.push_back(static_cast<std::uint32_t>(slots.size()));

    return topo;
}

} // namespace meshkit
