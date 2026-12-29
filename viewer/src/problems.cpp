#include "meshkit/viewer/problems.hpp"

#include "meshkit/analysis/validation.hpp"

namespace meshkit::viewer {

Problems findProblems(const Model& model) {
    const MeshTopology& topo = model.topology;
    Problems out;
    std::vector<bool> flagged(model.mesh.faces.size(), false);

    for (std::size_t i = 0; i < topo.edgeCount(); ++i) {
        const auto e = static_cast<std::uint32_t>(i);
        std::vector<std::uint32_t>* target = nullptr;
        switch (topo.edgeKind(e)) {
            case EdgeKind::Interior: break;
            case EdgeKind::Boundary: target = &out.boundaryEdges; break;
            case EdgeKind::NonManifold: target = &out.nonManifoldEdges; break;
            case EdgeKind::InconsistentWinding:
                target = &out.windingEdges;
                for (const auto& use : topo.usesOf(e)) flagged[use.face] = true;
                break;
        }
        if (!target) continue;
        target->push_back(topo.representative[topo.edges[i].a]);
        target->push_back(topo.representative[topo.edges[i].b]);
    }

    const double ratio = ValidationOptions{}.degenerateRatio;
    for (std::size_t f = 0; f < model.mesh.faces.size(); ++f) {
        const auto& v = model.mesh.faces[f];
        if (flagged[f]) out.windingFaces.insert(out.windingFaces.end(), v.begin(), v.end());
        if (isDegenerateFace(model.mesh, topo, static_cast<std::uint32_t>(f), ratio)) {
            out.degenerateFaces.insert(out.degenerateFaces.end(), v.begin(), v.end());
        }
    }

    out.components = connectedComponents(topo);
    return out;
}

} // namespace meshkit::viewer
