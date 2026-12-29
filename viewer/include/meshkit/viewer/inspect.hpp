#pragma once
// Tek bir yüzün, kenarın ya da vertex'in özellikleri. Hepsi core'un topolojisinden okunur.
// Kenar ve vertex indeksleri WELDED indekslerdir (Issue konumlarıyla aynı).
#include <array>
#include <cstdint>
#include <optional>
#include <vector>

#include "meshkit/mesh/topology.hpp"
#include "meshkit/mesh/triangle_mesh.hpp"

namespace meshkit::viewer {

struct Model {
    TriangleMesh mesh;
    MeshTopology topology;
    std::array<double, 3> origin{};   // Scene::origin: tıklama noktaları buna göredir
};

struct FaceInfo {
    std::uint32_t id = 0;
    std::array<std::uint32_t, 3> rawVertices{};
    std::array<std::uint32_t, 3> vertices{};      // welded
    std::array<Vec3d, 3> corners{};               // model koordinatı (bu yüzün ham vertex'leri)
    std::vector<std::uint32_t> edges;             // çökmüş yüzde boş
    double area = 0.0;
    std::optional<Vec3d> normal;                  // alanı sıfır olan yüzde yok
    bool collapsed = false;
};

struct EdgeInfo {
    std::uint32_t id = 0;
    std::array<std::uint32_t, 2> vertices{};      // welded
    std::array<std::uint32_t, 2> rawVertices{};   // temsilciler (çizim için)
    std::array<Vec3d, 2> ends{};
    double length = 0.0;
    EdgeKind kind = EdgeKind::Interior;
    std::vector<MeshTopology::EdgeUse> uses;      // komşu yüzler ve dolaşım yönleri
};

struct VertexInfo {
    std::uint32_t id = 0;
    std::uint32_t rawVertex = 0;                  // temsilci
    Vec3d position;
    std::vector<std::uint32_t> rawCopies;         // bu welded vertex'e eşlenen ham vertex'ler
    std::vector<std::uint32_t> faces;
    std::vector<std::uint32_t> edges;
};

// İndeks aralık dışıysa boş döner.
std::optional<FaceInfo> inspectFace(const Model& model, std::uint32_t face);
std::optional<EdgeInfo> inspectEdge(const Model& model, std::uint32_t edge);
// Komşuluk tabloda tutulmadığı için bütün yüzleri tarar: O(yüz sayısı).
std::optional<VertexInfo> inspectVertex(const Model& model, std::uint32_t vertex);

// İki welded vertex'i birleştiren kenar.
std::optional<std::uint32_t> findEdge(const Model& model, std::uint32_t a, std::uint32_t b);

// Tıklanan yüzde, tıklama noktasına (origin'e göre) en yakın kenar ya da köşe.
std::optional<std::uint32_t> nearestEdge(const Model& model, std::uint32_t face, const Vec3d& point);
std::optional<std::uint32_t> nearestVertex(const Model& model, std::uint32_t face, const Vec3d& point);

} // namespace meshkit::viewer
