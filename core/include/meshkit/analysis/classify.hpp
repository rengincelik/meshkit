#pragma once
// Validation'ın yüz ve parça tanımları. Sorunları tek tek göstermek isteyen araçlar
// (görüntüleyici) aynı ölçütü kullansın diye ayrı.
#include <cstddef>
#include <cstdint>
#include <limits>
#include <vector>

#include "meshkit/mesh/topology.hpp"
#include "meshkit/mesh/triangle_mesh.hpp"

namespace meshkit {

// Welding sonrası çökmüş ya da |cross(e1, e2)| <= ratio * (en uzun kenar)^2.
// Ön koşul: face geçerli ve topology bu mesh'e ait.
bool isDegenerateFace(const TriangleMesh& mesh, const MeshTopology& topology, std::uint32_t face,
                      double ratio);

struct Components {
    static constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

    std::vector<std::uint32_t> ofFace;   // yüz -> parça; çökmüş yüz kNone
    std::size_t count = 0;
};

// Yüzleri ortak KENAR üzerinden bağlar. Parçalar ilk yüzlerinin sırasıyla numaralanır.
Components connectedComponents(const MeshTopology& topology);

} // namespace meshkit
