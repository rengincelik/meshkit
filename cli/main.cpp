#include <algorithm>
#include <iostream>
#include <limits>

#include "meshkit/io/stl_importer.hpp"
#include "meshkit/version.hpp"

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << "meshcheck " << meshkit::version() << "\nusage: meshcheck <file.stl>\n";
        return 1;
    }

    auto mesh = meshkit::loadStl(argv[1]);
    if (!mesh) {
        std::cerr << "error: " << mesh.error().message << "\n";
        return 2;
    }

    constexpr double inf = std::numeric_limits<double>::infinity();
    meshkit::Vec3d lo{inf, inf, inf}, hi{-inf, -inf, -inf};
    for (const auto& v : mesh->vertices) {
        lo = {std::min(lo.x, v.x), std::min(lo.y, v.y), std::min(lo.z, v.z)};
        hi = {std::max(hi.x, v.x), std::max(hi.y, v.y), std::max(hi.z, v.z)};
    }

    std::cout << "file:      " << argv[1] << "\n"
              << "faces:     " << mesh->faceCount() << "\n"
              << "vertices:  " << mesh->vertexCount() << " (raw, not welded)\n"
              << "bbox min:  " << lo.x << " " << lo.y << " " << lo.z << "\n"
              << "bbox max:  " << hi.x << " " << hi.y << " " << hi.z << "\n"
              << "units:     unknown (source units not specified)\n";
    return 0;
}
