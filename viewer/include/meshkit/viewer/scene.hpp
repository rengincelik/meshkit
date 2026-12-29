#pragma once
// Görüntüleyicinin çizeceği veriyi core'dan üretir. Çizim kütüphanesi ya da tarayıcı
// bağımlılığı yoktur, bu yüzden native olarak test edilir; wasm/bindings.cpp yalnızca
// bunu JavaScript'e taşır.
#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "meshkit/report/result.hpp"
#include "meshkit/viewer/inspect.hpp"

namespace meshkit::viewer {

struct Scene {
    // Konumlar origin'e (bbox merkezi) göre float'tır: orijinden uzak modellerde float
    // hassasiyeti yetmez. Model koordinatı = origin + konum.
    std::array<double, 3> origin{};
    std::array<double, 3> halfSize{};        // bbox yarı boyutları (yalnızca yüzlerin vertex'leri)

    std::vector<float> positions;            // ham vertex başına x, y, z
    std::vector<std::uint32_t> triangles;    // yüz başına 3 ham vertex indeksi
    std::vector<std::uint32_t> edges;        // welded kenar başına 2 ham vertex indeksi
    std::vector<std::uint32_t> points;       // welded vertex başına 1 ham vertex indeksi

    std::string reportJson;                  // statistics + validation, CLI'ın --json şeması
};

// fileName yalnızca biçimi (uzantı) seçmek ve rapora yazmak için kullanılır.
// keep verilirse mesh ve topoloji, sonradan sorgulanmak üzere oraya taşınır.
Result<Scene> buildScene(std::string_view bytes, const std::string& fileName, Model* keep = nullptr);

} // namespace meshkit::viewer
