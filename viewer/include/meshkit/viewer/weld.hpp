#pragma once
// Welding'i adım adım göstermek için veri. buildTopology ham vertex'leri sırayla gezer; her
// vertex ya yeni bir welded vertex yaratır ya da var olana eklenir. Bu karar topolojinin
// weldedIndex ve representative tablolarından aynen geri okunur, welding yeniden yapılmaz.
#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

#include "meshkit/viewer/inspect.hpp"

namespace meshkit::viewer {

struct WeldStep {
    std::uint32_t rawVertex = 0;
    std::uint32_t welded = 0;              // weldedIndex[rawVertex]
    std::uint32_t representative = 0;      // o welded vertex'i yaratan ham vertex
    bool creates = false;                  // representative == rawVertex
    Vec3d position;                        // model koordinatı
    Vec3d target;                          // representative'in konumu
    double distance = 0.0;                 // position ile target arası
    // Yalnızca creates adımında: daha önce yaratılmış, bölgedeki en yakın welded vertex.
    // Toleranstan uzak olduğu için birleşilmeyen adayı gösterir.
    std::optional<std::uint32_t> nearest;
    double nearestDistance = 0.0;
};

struct WeldRegion {
    std::vector<std::uint32_t> faces;                        // yüz indeksleri, artan
    std::vector<WeldStep> steps;                             // ham vertex sırasıyla
    std::vector<std::array<std::uint32_t, 3>> triangles;     // steps içine indeks, faces ile eş
    double tolerance = 0.0;
    bool wholeMesh = false;
};

// seedFace ve komşularından en çok maxFaces yüzlük bir bölge. Mesh zaten o kadar küçükse
// tamamı döner (hiçbir yüzün kullanmadığı vertex'ler dahil). seedFace aralık dışıysa ya da
// maxFaces sıfırsa boş döner.
std::optional<WeldRegion> weldRegion(const Model& model, std::uint32_t seedFace,
                                     std::size_t maxFaces);

} // namespace meshkit::viewer
