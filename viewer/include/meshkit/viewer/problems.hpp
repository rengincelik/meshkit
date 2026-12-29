#pragma once
// Bütün sorunlu elemanlar ve bağlı parçalar. Issue listesi tür başına sınırlı olduğu için
// vurgulama buradan yapılır; ölçütler core'unkilerdir (edgeKind, classify.hpp).
#include <cstdint>
#include <vector>

#include "meshkit/analysis/classify.hpp"
#include "meshkit/viewer/inspect.hpp"

namespace meshkit::viewer {

struct Problems {
    // Çizim için ham vertex indeksleri; kenarlarda kenar başına 2.
    std::vector<std::uint32_t> boundaryEdges;
    std::vector<std::uint32_t> nonManifoldEdges;
    std::vector<std::uint32_t> windingEdges;
    std::vector<std::uint32_t> windingFaces;       // tutarsız kenarların komşu yüzleri, yüz başına 3
    std::vector<std::uint32_t> degenerateFaces;    // yüz başına 3
    Components components;
};

Problems findProblems(const Model& model);

} // namespace meshkit::viewer
