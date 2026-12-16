#pragma once
#include <cstddef>

#include "meshkit/analysis/analysis.hpp"

namespace meshkit {

struct ValidationOptions {
    // Her sorun türü için en fazla bu kadar konumlu Issue saklanır. Toplam sayı her zaman
    // metric olarak kalır. Milyonlarca boundary edge'i olan bir mesh'te sonuç şişmesin diye.
    std::size_t maxIssuesPerCode = 100;

    // Üçgen "çökmüş" sayılır: |cross(e1, e2)| <= degenerateRatio * (en uzun kenar)^2.
    // Oran boyutsuzdur, yani mesh ölçeğinden bağımsızdır. Eşik 1e-6: STL koordinatları
    // float32 olduğundan, gerçekte doğrusal olan üç nokta ~1e-7 gürültüyle gelir.
    double degenerateRatio = 1e-6;
};

// Mesh'te neyin yanlış olduğunu ve nerede olduğunu bulur. Mesh'e dokunmaz.
//
// Issue kodları (ağırlık sırasıyla):
//   non_manifold_edge      Error    3+ yüzün paylaştığı kenar          location: Edge {a, b}
//   inconsistent_winding   Error    komşu iki yüz kenarı aynı yönde    location: Edge {a, b}
//                                   dolaşıyor (biri ters çevrilmiş)
//   boundary_edge          Warning  tek yüzün kullandığı kenar (delik) location: Edge {a, b}
//   degenerate_triangle    Warning  alanı ihmal edilebilir ya da       location: Face {f}
//                                   welding sonrası çökmüş üçgen
//   multiple_components    Info     birden çok bağlı parça
//   issue_list_truncated   Info     maxIssuesPerCode aşıldı
// Edge konumundaki indeksler BİRLEŞİK (welded) vertex indeksleridir; konum için
// mesh.vertices[topology.representative[w]] kullanılır.
//
// Metric'ler: duplicate_vertex_count, degenerate_triangle_count, boundary_edge_count,
// non_manifold_edge_count, inconsistent_winding_edge_count, component_count,
// euler_characteristic, is_watertight.
//
// Durum: Error türünden sorun varsa Failed, yoksa Warning türünden varsa Warnings, yoksa
// Passed (Info sorunlar durumu etkilemez). Duplicate vertex bir sorun değil, metric'tir:
// STL'de her köşe zaten birkaç kez yazılır.
//
// Bağlı bileşen: yüzler ortak KENAR üzerinden bağlanır (yalnızca bir köşeyi paylaşmak
// yetmez). Çökmüş yüzler bileşen sayılmaz.
class ValidationAnalysis final : public IAnalysis {
public:
    explicit ValidationAnalysis(ValidationOptions options = {}) : options_(options) {}

    std::string name() const override { return "validation"; }
    Result<AnalysisResult> run(const AnalysisContext& ctx) const override;

private:
    ValidationOptions options_;
};

} // namespace meshkit
