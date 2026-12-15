#pragma once
#include "meshkit/analysis/analysis.hpp"

namespace meshkit {

// Temel sayılar, sınırlayıcı kutu, yüzey alanı ve işaretli hacim.
//
// Metric'ler: face_count, vertex_count (ham), welded_vertex_count, edge_count,
// bbox_min_{x,y,z}, bbox_max_{x,y,z}, bbox_size_{x,y,z}, bbox_diagonal,
// surface_area, signed_volume.
//
// signed_volume yalnızca mesh kapalı (her kenar tam 2 yüz) VE tutarlı yönlü ise
// anlamlıdır (diverjans teoremi). Aksi halde metric hiç eklenmez ve
// "volume_unreliable" uyarısı verilir; değer referans noktasına bağlı çıkardı.
// Negatif hacim yüzlerin içe baktığını gösterir: "negative_volume" uyarısı.
//
// Toplamalar double ve Neumaier telafili; hacim bbox merkezine göre hesaplanır,
// böylece orijinden uzak koordinatlarda hassasiyet kaybı olmaz.
class StatisticsAnalysis final : public IAnalysis {
public:
    std::string name() const override { return "statistics"; }
    Result<AnalysisResult> run(const AnalysisContext& ctx) const override;
};

} // namespace meshkit
