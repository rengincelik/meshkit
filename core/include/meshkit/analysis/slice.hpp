#pragma once
// Mesh'i eksene dik bir düzlemle keser ve kapalı 2B konturlar (outline) üretir.
#include <array>
#include <cstdint>
#include <vector>

#include "meshkit/mesh/topology.hpp"
#include "meshkit/mesh/triangle_mesh.hpp"
#include "meshkit/report/result.hpp"

namespace meshkit {

enum class Axis { X, Y, Z };

struct Point2 {
    double u = 0.0;
    double v = 0.0;
};

// Kapalı kontur: son nokta ilk noktaya bağlanır (ilk nokta tekrar edilmez).
using Outline = std::vector<Point2>;

// sliceMesh'in ara adımları (görüntüleyici için). Sonucu etkilemez.
struct SliceTrace {
    // Düzlemin kestiği bir kenar ve kesişim noktası.
    struct Crossing {
        std::uint32_t edge = 0;     // topology.edges indeksi
        double da = 0.0;            // kenarın a ve b uçlarının düzleme işaretli uzaklığı
        double db = 0.0;
        Vec3d point;
    };
    // Kesilen bir üçgenin verdiği doğru parçası.
    struct Segment {
        std::uint32_t face = 0;
        std::array<std::uint32_t, 2> ends{};   // crossings indeksi
    };
    std::vector<Crossing> crossings;              // bulunma sırasıyla
    std::vector<Segment> segments;                // yüz sırasıyla
    std::vector<std::vector<std::uint32_t>> loops;  // dönen her outline için crossings sırası
};

// Düzlem: seçilen eksen = offset. 2B eksenler sağ el sırasıyla:
//   Z -> (x, y),  X -> (y, z),  Y -> (z, x)
//
// Düzlemin tam üstündeki vertex "üst tarafta" sayılır. Bu yüzden kesilen her üçgen
// tam bir doğru parçası verir; bedeli: bir şeklin tam ALT yüzünden kesmek boş,
// tam ÜST yüzünden kesmek dolu sonuç verir.
//
// Düzlem mesh'e değmiyorsa sonuç boş listedir (hata değil). Kontur kapanmıyorsa
// (düzlem bir delikten ya da non-manifold bir kenardan geçiyorsa) MalformedFile döner.
//
// trace verilirse temizlenip doldurulur. Kontur kapanmasa da bütün parçalar yazılır
// (loops boş kalır); dönen sonuç trace olsa da olmasa da aynıdır.
Result<std::vector<Outline>> sliceMesh(const TriangleMesh& mesh, const MeshTopology& topology,
                                       Axis axis, double offset,
                                       SliceTrace* trace = nullptr);

} // namespace meshkit
