#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <span>
#include <stop_token>
#include <vector>

#include "meshkit/mesh/triangle_mesh.hpp"
#include "meshkit/report/result.hpp"

namespace meshkit {

// Bir kenarın, onu kullanan yüzlere göre sağlık durumu.
enum class EdgeKind {
    Interior,             // tam 2 yüz ve zıt yönlü dolaşıyor: sağlıklı iç kenar
    Boundary,             // yalnızca 1 yüz: mesh burada açık (delik)
    NonManifold,          // 3 veya daha fazla yüz
    InconsistentWinding   // 2 yüz ama aynı yönde dolaşıyor: biri ters çevrilmiş
};

// Kaynak mesh'i DEĞİŞTİRMEZ. Welding (vertex birleştirme) ve komşuluk bilgisi,
// ham vertex indekslerinden "birleşik" (welded) indekslere bir eşleme olarak
// türetilir. Analizler topoloji için bunu, konum için TriangleMesh'i kullanır.
struct MeshTopology {
    static constexpr std::uint32_t kInvalidEdge = std::numeric_limits<std::uint32_t>::max();

    struct Edge {
        std::uint32_t a;   // a < b, birleşik vertex indeksleri
        std::uint32_t b;
    };

    struct EdgeUse {
        std::uint32_t face;
        bool forward;      // true: yüz kenarı a -> b yönünde dolaşıyor
    };

    // --- welding ---
    double weldTolerance = 0.0;                    // mutlak, mesh ölçeğinden türetildi
    std::vector<std::uint32_t> weldedIndex;        // ham vertex -> birleşik vertex
    std::vector<std::uint32_t> representative;     // birleşik vertex -> ilk ham vertex (konum için)
    std::vector<std::array<std::uint32_t, 3>> faces;   // yüzler, birleşik indekslerle

    // --- kenarlar ---
    std::vector<Edge> edges;
    std::vector<std::uint32_t> edgeUseOffsets;     // edges.size() + 1 eleman (CSR)
    std::vector<EdgeUse> edgeUses;                 // kenar e'nin kullanımları: [offsets[e], offsets[e+1])
    // faceEdges[f][k]: faces[f][k] -> faces[f][(k+1)%3] kenarının indeksi.
    // Çökmüş (collapsed) yüzde üç değer de kInvalidEdge'dir.
    std::vector<std::array<std::uint32_t, 3>> faceEdges;

    std::size_t weldedVertexCount() const { return representative.size(); }
    std::size_t edgeCount() const { return edges.size(); }

    std::span<const EdgeUse> usesOf(std::uint32_t edge) const {
        return {edgeUses.data() + edgeUseOffsets[edge],
                edgeUseOffsets[edge + 1] - edgeUseOffsets[edge]};
    }

    // Kenarı kullanan yüzlerin sayısına ve yönüne bakarak sınıflandırır.
    // statistics ve validation aynı tanımı paylaşsın diye burada durur.
    EdgeKind edgeKind(std::uint32_t edge) const {
        const auto uses = usesOf(edge);
        if (uses.size() == 2) {
            return uses[0].forward == uses[1].forward ? EdgeKind::InconsistentWinding
                                                      : EdgeKind::Interior;
        }
        return uses.size() == 1 ? EdgeKind::Boundary : EdgeKind::NonManifold;
    }

    // Birleştirme sonrası iki köşesi aynı vertex'e düşen yüz. Kenar tablosuna girmez.
    bool isCollapsed(std::uint32_t face) const { return faceEdges[face][0] == kInvalidEdge; }
};

// relTolerance: welding yarıçapı = relTolerance * bbox köşegeni (ölçekten bağımsız).
// 0 verilirse yalnızca birebir aynı koordinatlar birleşir.
// Birleştirme açgözlüdür: her vertex, yarıçapı içindeki EN YAKIN mevcut birleşik
// vertex'e eşlenir, yoksa yenisi olur. Zincirleme (A~B, B~C ama A!~C) kümeleri
// tek vertex'e çökertilmez. Birleşik vertex konumu = ilk ham vertex'in konumu.
//
// Hatalar: EmptyMesh, MalformedFile (indeks aralık dışı / sonlu olmayan koordinat),
// UnsupportedFormat (32-bit indekse sığmayan boyut), Cancelled, Internal (geçersiz tolerans).
Result<MeshTopology> buildTopology(const TriangleMesh& mesh, double relTolerance = 1e-6,
                                   std::stop_token stop = {});

} // namespace meshkit
