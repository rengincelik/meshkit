// Scene'i JavaScript'e taşıyan ince katman. Burada hesap yapılmaz.
#include <emscripten/bind.h>
#include <emscripten/val.h>

#include <string>
#include <vector>

#include "meshkit/viewer/scene.hpp"

namespace {

using emscripten::val;

// WASM belleğine bakan görünümün JS tarafında bağımsız bir kopyasını alır: bellek
// büyüdüğünde ya da vektör yok edildiğinde görünüm geçersiz olur.
template <class T>
val copy(const std::vector<T>& v) {
    return val(emscripten::typed_memory_view(v.size(), v.data())).template call<val>("slice");
}

template <std::size_t N>
val array(const std::array<double, N>& a) {
    val out = val::array();
    for (double x : a) out.call<void>("push", x);
    return out;
}

// bytes: Uint8Array. Dönüş: { error } ya da sahne alanları.
val buildScene(const std::string& bytes, const std::string& fileName) {
    val out = val::object();
    const auto scene = meshkit::viewer::buildScene(bytes, fileName);
    if (!scene) {
        out.set("error", scene.error().message);
        return out;
    }
    out.set("origin", array(scene->origin));
    out.set("halfSize", array(scene->halfSize));
    out.set("positions", copy(scene->positions));
    out.set("triangles", copy(scene->triangles));
    out.set("edges", copy(scene->edges));
    out.set("points", copy(scene->points));
    out.set("reportJson", scene->reportJson);
    return out;
}

} // namespace

EMSCRIPTEN_BINDINGS(meshkit_viewer) {
    emscripten::function("buildScene", &buildScene);
}
