#include "meshkit/viewer/weld.hpp"

#include <algorithm>
#include <unordered_map>

namespace meshkit::viewer {
namespace {

// Tohum yüzden başlayıp ortak welded vertex üzerinden halka halka büyür. Komşuluk tablosu
// tutulmadığı için her halka bütün yüzleri tarar.
std::vector<std::uint32_t> grow(const MeshTopology& topo, std::uint32_t seed, std::size_t maxFaces) {
    std::vector<std::uint32_t> faces{seed};
    std::vector<bool> taken(topo.faces.size(), false);
    std::vector<bool> marked(topo.weldedVertexCount(), false);
    taken[seed] = true;
    std::size_t ringStart = 0;
    while (faces.size() < maxFaces && ringStart < faces.size()) {
        for (std::size_t i = ringStart; i < faces.size(); ++i) {
            for (std::uint32_t w : topo.faces[faces[i]]) marked[w] = true;
        }
        ringStart = faces.size();
        for (std::size_t f = 0; f < topo.faces.size() && faces.size() < maxFaces; ++f) {
            const auto& w = topo.faces[f];
            if (taken[f] || !(marked[w[0]] || marked[w[1]] || marked[w[2]])) continue;
            taken[f] = true;
            faces.push_back(static_cast<std::uint32_t>(f));
        }
    }
    std::sort(faces.begin(), faces.end());
    return faces;
}

} // namespace

std::optional<WeldRegion> weldRegion(const Model& model, std::uint32_t seedFace,
                                     std::size_t maxFaces) {
    const MeshTopology& topo = model.topology;
    if (maxFaces == 0 || seedFace >= model.mesh.faces.size()) return std::nullopt;

    WeldRegion region;
    region.tolerance = topo.weldTolerance;
    region.wholeMesh = model.mesh.faces.size() <= maxFaces;

    std::vector<std::uint32_t> raw;
    if (region.wholeMesh) {
        for (std::size_t f = 0; f < model.mesh.faces.size(); ++f) {
            region.faces.push_back(static_cast<std::uint32_t>(f));
        }
        for (std::size_t i = 0; i < model.mesh.vertices.size(); ++i) {
            raw.push_back(static_cast<std::uint32_t>(i));
        }
    } else {
        region.faces = grow(topo, seedFace, maxFaces);
        for (std::uint32_t f : region.faces) {
            raw.insert(raw.end(), model.mesh.faces[f].begin(), model.mesh.faces[f].end());
        }
        std::sort(raw.begin(), raw.end());
        raw.erase(std::unique(raw.begin(), raw.end()), raw.end());
    }

    std::unordered_map<std::uint32_t, std::uint32_t> local;   // ham indeks -> adım
    std::vector<std::uint32_t> seen;                          // şimdiye kadar görülen welded
    std::vector<bool> isSeen(topo.weldedVertexCount(), false);
    for (std::uint32_t i : raw) {
        WeldStep step;
        step.rawVertex = i;
        step.welded = topo.weldedIndex[i];
        step.representative = topo.representative[step.welded];
        step.creates = step.representative == i;
        step.position = model.mesh.vertices[i];
        step.target = model.mesh.vertices[step.representative];
        step.distance = norm(step.position - step.target);
        if (step.creates) {
            for (std::uint32_t w : seen) {
                // Yalnızca i'den önce yaratılmış olanlar adaydı.
                if (topo.representative[w] > i) continue;
                const double d = norm(model.mesh.vertices[topo.representative[w]] - step.position);
                if (!step.nearest || d < step.nearestDistance) {
                    step.nearest = w;
                    step.nearestDistance = d;
                }
            }
        }
        if (!isSeen[step.welded]) {
            isSeen[step.welded] = true;
            seen.push_back(step.welded);
        }
        local.emplace(i, static_cast<std::uint32_t>(region.steps.size()));
        region.steps.push_back(step);
    }

    for (std::uint32_t f : region.faces) {
        const auto& v = model.mesh.faces[f];
        region.triangles.push_back({local.at(v[0]), local.at(v[1]), local.at(v[2])});
    }
    return region;
}

} // namespace meshkit::viewer
