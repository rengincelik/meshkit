// Scene ve inspect fonksiyonlarını JavaScript'e taşıyan ince katman. Burada hesap yapılmaz.
#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <optional>
#include <string>
#include <vector>

#include "meshkit/viewer/problems.hpp"
#include "meshkit/viewer/scene.hpp"
#include "meshkit/viewer/slice.hpp"
#include "meshkit/viewer/weld.hpp"

namespace {

using emscripten::val;
namespace viewer = meshkit::viewer;

// Worker başına tek dosya: seçim sorguları için mesh ve topoloji burada tutulur.
std::optional<viewer::Model> gModel;

// WASM belleğine bakan görünümün JS tarafında bağımsız bir kopyasını alır: bellek
// büyüdüğünde ya da vektör yok edildiğinde görünüm geçersiz olur.
template <class T>
val copy(const std::vector<T>& v) {
    return val(emscripten::typed_memory_view(v.size(), v.data())).template call<val>("slice");
}

template <class Range>
val list(const Range& values) {
    val out = val::array();
    for (const auto& x : values) out.call<void>("push", x);
    return out;
}

val point(const meshkit::Vec3d& p) {
    return list(std::array<double, 3>{p.x, p.y, p.z});
}

// bytes: Uint8Array. Dönüş: { error } ya da sahne alanları.
val buildScene(const std::string& bytes, const std::string& fileName) {
    val out = val::object();
    gModel.emplace();
    const auto scene = viewer::buildScene(bytes, fileName, &*gModel);
    if (!scene) {
        gModel.reset();
        out.set("error", scene.error().message);
        return out;
    }
    out.set("origin", list(scene->origin));
    out.set("halfSize", list(scene->halfSize));
    out.set("positions", copy(scene->positions));
    out.set("triangles", copy(scene->triangles));
    out.set("edges", copy(scene->edges));
    out.set("points", copy(scene->points));
    out.set("reportJson", scene->reportJson);
    return out;
}

const char* kindName(meshkit::EdgeKind kind) {
    switch (kind) {
        case meshkit::EdgeKind::Interior: return "interior";
        case meshkit::EdgeKind::Boundary: return "boundary";
        case meshkit::EdgeKind::NonManifold: return "non-manifold";
        case meshkit::EdgeKind::InconsistentWinding: return "inconsistent winding";
    }
    return "?";
}

// "draw" alanı vurgulanacak elemanların ham vertex indeksleridir.
val drawData(const std::vector<std::uint32_t>& faces, const std::vector<std::uint32_t>& edges,
             const std::vector<std::uint32_t>& points) {
    val draw = val::object();
    draw.set("triangles", copy(faces));
    draw.set("edges", copy(edges));
    draw.set("points", copy(points));
    return draw;
}

void appendFace(std::vector<std::uint32_t>& out, std::uint32_t f) {
    const auto& v = gModel->mesh.faces[f];
    out.insert(out.end(), v.begin(), v.end());
}

void appendEdge(std::vector<std::uint32_t>& out, std::uint32_t e) {
    const auto& t = gModel->topology;
    out.push_back(t.representative[t.edges[e].a]);
    out.push_back(t.representative[t.edges[e].b]);
}

val faceInfo(std::uint32_t id) {
    const auto f = viewer::inspectFace(*gModel, id);
    if (!f) return val::null();
    val out = val::object();
    out.set("type", std::string("face"));
    out.set("id", f->id);
    out.set("vertices", list(f->vertices));
    out.set("rawVertices", list(f->rawVertices));
    val corners = val::array();
    for (const auto& c : f->corners) corners.call<void>("push", point(c));
    out.set("corners", corners);
    out.set("edges", list(f->edges));
    out.set("area", f->area);
    out.set("normal", f->normal ? point(*f->normal) : val::null());
    out.set("collapsed", f->collapsed);

    std::vector<std::uint32_t> faces, edges, points(f->rawVertices.begin(), f->rawVertices.end());
    appendFace(faces, id);
    for (std::uint32_t e : f->edges) appendEdge(edges, e);
    out.set("draw", drawData(faces, edges, points));
    return out;
}

val edgeInfo(std::uint32_t id) {
    const auto e = viewer::inspectEdge(*gModel, id);
    if (!e) return val::null();
    val out = val::object();
    out.set("type", std::string("edge"));
    out.set("id", e->id);
    out.set("vertices", list(e->vertices));
    val ends = val::array();
    for (const auto& p : e->ends) ends.call<void>("push", point(p));
    out.set("ends", ends);
    out.set("length", e->length);
    out.set("kind", std::string(kindName(e->kind)));
    val uses = val::array();
    std::vector<std::uint32_t> faces, edges, points(e->rawVertices.begin(), e->rawVertices.end());
    for (const auto& use : e->uses) {
        val u = val::object();
        u.set("face", use.face);
        u.set("forward", use.forward);
        uses.call<void>("push", u);
        appendFace(faces, use.face);
    }
    out.set("uses", uses);
    appendEdge(edges, id);
    out.set("draw", drawData(faces, edges, points));
    return out;
}

val vertexInfo(std::uint32_t id) {
    const auto v = viewer::inspectVertex(*gModel, id);
    if (!v) return val::null();
    val out = val::object();
    out.set("type", std::string("vertex"));
    out.set("id", v->id);
    out.set("position", point(v->position));
    out.set("rawCopies", list(v->rawCopies));
    out.set("faces", list(v->faces));
    out.set("edges", list(v->edges));

    std::vector<std::uint32_t> faces, edges, points{v->rawVertex};
    for (std::uint32_t f : v->faces) appendFace(faces, f);
    for (std::uint32_t e : v->edges) appendEdge(edges, e);
    out.set("draw", drawData(faces, edges, points));
    return out;
}

// Welding görünümü için bölge; tohum yüz yoksa null.
val weld(std::uint32_t seedFace, std::uint32_t maxFaces) {
    if (!gModel) return val::null();
    const auto r = viewer::weldRegion(*gModel, seedFace, maxFaces);
    if (!r) return val::null();
    val out = val::object();
    out.set("tolerance", r->tolerance);
    out.set("wholeMesh", r->wholeMesh);
    out.set("origin", list(gModel->origin));
    val steps = val::array();
    for (const auto& s : r->steps) {
        val step = val::object();
        step.set("rawVertex", s.rawVertex);
        step.set("welded", s.welded);
        step.set("representative", s.representative);
        step.set("creates", s.creates);
        step.set("position", point(s.position));
        step.set("target", point(s.target));
        step.set("distance", s.distance);
        step.set("nearest", s.nearest ? val(*s.nearest) : val::null());
        step.set("nearestDistance", s.nearestDistance);
        steps.call<void>("push", step);
    }
    out.set("steps", steps);
    val triangles = val::array();
    for (const auto& t : r->triangles) triangles.call<void>("push", list(t));
    out.set("triangles", triangles);
    return out;
}

// Bütün sorunlu elemanlar ve parça numaraları.
val problems() {
    if (!gModel) return val::null();
    const auto p = viewer::findProblems(*gModel);
    val out = val::object();
    out.set("boundaryEdges", copy(p.boundaryEdges));
    out.set("nonManifoldEdges", copy(p.nonManifoldEdges));
    out.set("windingEdges", copy(p.windingEdges));
    out.set("windingFaces", copy(p.windingFaces));
    out.set("degenerateFaces", copy(p.degenerateFaces));
    val components = val::object();
    components.set("ofFace", copy(p.components.ofFace));
    components.set("count", static_cast<std::uint32_t>(p.components.count));
    out.set("components", components);
    return out;
}

// axis: 0 = X, 1 = Y, 2 = Z.
val slice(int axis, double value, bool fraction) {
    if (!gModel) return val::null();
    const auto s = viewer::sliceModel(*gModel, static_cast<meshkit::Axis>(axis), value, fraction);
    val out = val::object();
    out.set("axis", axis);
    out.set("offset", s.offset);
    out.set("min", s.min);
    out.set("max", s.max);
    out.set("points", copy(s.points));
    out.set("edgeVertices", copy(s.edgeVertices));
    out.set("distances", copy(s.distances));
    out.set("segmentFaces", copy(s.segmentFaces));
    out.set("segmentPoints", copy(s.segmentPoints));
    out.set("loopPoints", copy(s.loopPoints));
    out.set("loopOffsets", copy(s.loopOffsets));
    out.set("loopAreas", copy(s.loopAreas));
    out.set("loopLengths", copy(s.loopLengths));
    out.set("openPoints", copy(s.openPoints));
    out.set("error", s.error);
    return out;
}

// type: "face" | "edge" | "vertex". Eleman yoksa null.
val inspect(const std::string& type, std::uint32_t id) {
    if (!gModel) return val::null();
    if (type == "face") return faceInfo(id);
    if (type == "edge") return edgeInfo(id);
    return vertexInfo(id);
}

// Issue konumundaki iki welded vertex'ten kenar.
val inspectEdgeByVertices(std::uint32_t a, std::uint32_t b) {
    if (!gModel) return val::null();
    const auto e = viewer::findEdge(*gModel, a, b);
    return e ? edgeInfo(*e) : val::null();
}

// Tıklanan yüz ve origin'e göre tıklama noktasından, istenen türde eleman.
val pick(const std::string& type, std::uint32_t face, double x, double y, double z) {
    if (!gModel) return val::null();
    if (type == "face") return faceInfo(face);
    const meshkit::Vec3d p{x, y, z};
    if (type == "edge") {
        const auto e = viewer::nearestEdge(*gModel, face, p);
        return e ? edgeInfo(*e) : val::null();
    }
    const auto v = viewer::nearestVertex(*gModel, face, p);
    return v ? vertexInfo(*v) : val::null();
}

} // namespace

EMSCRIPTEN_BINDINGS(meshkit_viewer) {
    emscripten::function("buildScene", &buildScene);
    emscripten::function("inspect", &inspect);
    emscripten::function("inspectEdgeByVertices", &inspectEdgeByVertices);
    emscripten::function("pick", &pick);
    emscripten::function("weld", &weld);
    emscripten::function("problems", &problems);
    emscripten::function("slice", &slice);
}
