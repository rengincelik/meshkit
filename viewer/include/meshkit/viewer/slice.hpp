#pragma once
// Kesiti adım adım göstermek için veri. Kesiti core'daki sliceMesh yapar; burada yalnızca
// SliceTrace çizime ve panele uygun düz dizilere çevrilir.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "meshkit/analysis/slice.hpp"
#include "meshkit/viewer/inspect.hpp"

namespace meshkit::viewer {

struct Slice {
    double offset = 0.0;
    double min = 0.0;                          // mesh'in seçilen eksendeki aralığı
    double max = 0.0;

    // Kesişim noktaları, bulunma sırasıyla.
    std::vector<double> points;                // nokta başına x, y, z (model koordinatı)
    std::vector<std::uint32_t> edgeVertices;   // nokta başına kesilen kenarın welded uçları a, b
    std::vector<double> distances;             // nokta başına da, db

    std::vector<std::uint32_t> segmentFaces;   // yüz sırasıyla
    std::vector<std::uint32_t> segmentPoints;  // parça başına 2 nokta indeksi

    std::vector<std::uint32_t> loopPoints;     // bütün konturların noktaları art arda
    std::vector<std::uint32_t> loopOffsets;    // i. kontur: [offsets[i], offsets[i+1])
    std::vector<double> loopAreas;             // 2B outline'dan; yön anlamlı değil, mutlak değer
    std::vector<double> loopLengths;

    std::vector<std::uint32_t> openPoints;     // tam iki parçaya ait olmayan noktalar
    std::string error;                         // sliceMesh'in hatası; boşsa kesit tamam
};

// value: düzlemin konumu. fraction ise [min, max] aralığında 0..1 oranı olarak okunur.
Slice sliceModel(const Model& model, Axis axis, double value, bool fraction);

} // namespace meshkit::viewer
