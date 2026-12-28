#pragma once
// Mesh'i eksene dik bir düzlemle keser ve kapalı 2B konturlar (outline) üretir.
#include <array>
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

// Düzlem: seçilen eksen = offset. 2B eksenler sağ el sırasıyla:
//   Z -> (x, y),  X -> (y, z),  Y -> (z, x)
//
// Düzlemin tam üstündeki vertex "üst tarafta" sayılır. Bu yüzden kesilen her üçgen
// tam bir doğru parçası verir; bedeli: bir şeklin tam ALT yüzünden kesmek boş,
// tam ÜST yüzünden kesmek dolu sonuç verir.
//
// Düzlem mesh'e değmiyorsa sonuç boş listedir (hata değil). Kontur kapanmıyorsa
// (düzlem bir delikten ya da non-manifold bir kenardan geçiyorsa) MalformedFile döner.
Result<std::vector<Outline>> sliceMesh(const TriangleMesh& mesh, const MeshTopology& topology,
                                       Axis axis, double offset);

} // namespace meshkit
