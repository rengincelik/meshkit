#include <gtest/gtest.h>

#include <cmath>
#include <iomanip>
#include <sstream>
#include <string>

#include "meshkit/analysis/statistics.hpp"
#include "meshkit/analysis/validation.hpp"
#include "meshkit/io/obj_importer.hpp"
#include "meshkit/io/stl_importer.hpp"
#include "meshkit/mesh/topology.hpp"

using namespace meshkit;

namespace {

const char* kCubeVertices =
    "v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nv 0 0 1\nv 1 0 1\nv 1 1 1\nv 0 1 1\n";

// Dış normale bakan kup, dörtgenlerle (tools/gen_test_data.py ile aynı).
const char* kCubeQuads =
    "f 1 4 3 2\nf 5 6 7 8\nf 1 2 6 5\nf 4 8 7 3\nf 1 5 8 4\nf 2 3 7 6\n";

std::string cubeQuadsObj() { return std::string(kCubeVertices) + kCubeQuads; }

std::string dataFile(const std::string& name) {
    return std::string(MESHKIT_TEST_DATA_DIR) + "/" + name;
}

struct Analyzed {
    TriangleMesh mesh;
    AnalysisResult stats;
    AnalysisResult valid;
};

double metric(const AnalysisResult& r, const std::string& name, double fallback = -1.0) {
    for (const auto& m : r.metrics)
        if (m.name == name) return m.value;
    return fallback;
}

Analyzed analyze(TriangleMesh mesh) {
    Analyzed a;
    a.mesh = std::move(mesh);
    auto topo = buildTopology(a.mesh);
    EXPECT_TRUE(topo.has_value());
    if (!topo) return a;
    AnalysisContext ctx{a.mesh, *topo};
    auto s = StatisticsAnalysis{}.run(ctx);
    auto v = ValidationAnalysis{}.run(ctx);
    EXPECT_TRUE(s.has_value());
    EXPECT_TRUE(v.has_value());
    if (s) a.stats = *s;
    if (v) a.valid = *v;
    return a;
}

TriangleMesh mustParse(const std::string& text) {
    auto m = parseObj(text);
    EXPECT_TRUE(m.has_value()) << (m ? "" : m.error().message);
    return m ? *m : TriangleMesh{};
}

void expectUnitCube(const Analyzed& a) {
    EXPECT_NEAR(metric(a.stats, "surface_area"), 6.0, 1e-12);
    EXPECT_NEAR(metric(a.stats, "signed_volume"), 1.0, 1e-12);
    EXPECT_EQ(metric(a.valid, "boundary_edge_count"), 0.0);
    EXPECT_EQ(metric(a.valid, "inconsistent_winding_edge_count"), 0.0);
    EXPECT_EQ(metric(a.valid, "euler_characteristic"), 2.0);
    EXPECT_EQ(a.valid.status, AnalysisStatus::Passed);
}

Error mustFail(const std::string& text) {
    auto m = parseObj(text);
    EXPECT_FALSE(m.has_value()) << "expected a parse error";
    return m ? Error{ErrorCode::Internal, "parsed"} : m.error();
}

} // namespace

// --- geçerli girdiler ---

TEST(ObjParse, TriangleCubeSharesVertices) {
    std::string text = kCubeVertices;
    text += "f 1 4 3\nf 1 3 2\nf 5 6 7\nf 5 7 8\nf 1 2 6\nf 1 6 5\n"
            "f 4 8 7\nf 4 7 3\nf 1 5 8\nf 1 8 4\nf 2 3 7\nf 2 7 6\n";
    const auto mesh = mustParse(text);
    EXPECT_EQ(mesh.vertexCount(), 8u);   // STL'deki gibi 36 değil: paylaşımlı
    EXPECT_EQ(mesh.faceCount(), 12u);
    expectUnitCube(analyze(mesh));
}

TEST(ObjParse, QuadsAreFanTriangulatedWithWindingPreserved) {
    const auto mesh = mustParse(cubeQuadsObj());
    EXPECT_EQ(mesh.faceCount(), 12u);
    // (a,b,c,d) -> (a,b,c), (a,c,d): ilk dörtgen "1 4 3 2" -> (0,3,2), (0,2,1)
    EXPECT_EQ(mesh.faces[0], (std::array<std::uint32_t, 3>{0, 3, 2}));
    EXPECT_EQ(mesh.faces[1], (std::array<std::uint32_t, 3>{0, 2, 1}));
    // Yön korunmazsa hacim negatif ya da güvenilmez çıkardı.
    expectUnitCube(analyze(mesh));
}

TEST(ObjParse, ConvexHexagonFanGivesNMinusTwoTrianglesWithCorrectArea) {
    std::ostringstream o;
    o << std::setprecision(17);   // varsayılan 6 hane alan hatası yaratırdı
    const double pi = std::acos(-1.0);
    for (int k = 0; k < 6; ++k) o << "v " << std::cos(k * pi / 3) << " " << std::sin(k * pi / 3) << " 0\n";
    o << "f 1 2 3 4 5 6\n";
    const auto mesh = mustParse(o.str());
    EXPECT_EQ(mesh.faceCount(), 4u);
    EXPECT_NEAR(metric(analyze(mesh).stats, "surface_area"), 3.0 * std::sqrt(3.0) / 2.0, 1e-12);
}

TEST(ObjParse, AllFaceReferenceFormsGiveTheSameFace) {
    const std::string v = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nvn 0 0 1\n";
    for (const char* face : {"f 1 2 3", "f 1/1 2/2 3/3", "f 1//1 2//1 3//1", "f 1/1/1 2/2/1 3/3/1",
                             "f +1 +2 +3"}) {
        const auto mesh = mustParse(v + face + "\n");
        ASSERT_EQ(mesh.faceCount(), 1u) << face;
        EXPECT_EQ(mesh.faces[0], (std::array<std::uint32_t, 3>{0, 1, 2})) << face;
    }
}

TEST(ObjParse, NegativeIndicesAreRelativeToTheVerticesDefinedSoFar) {
    // Dosyadaki her yüz yalnızca negatif indeks kullanıyor ve pozitif sürümle aynı mesh'i verir.
    std::string neg = kCubeVertices;
    neg += "f -8 -5 -6 -7\nf -4 -3 -2 -1\nf -8 -7 -3 -4\nf -5 -1 -2 -6\nf -8 -4 -1 -5\nf -7 -6 -2 -3\n";
    const auto a = mustParse(neg);
    const auto b = mustParse(cubeQuadsObj());
    EXPECT_EQ(a.faces, b.faces);
    expectUnitCube(analyze(a));
}

TEST(ObjParse, NegativeIndexUsesTheCountAtThePointOfTheFace) {
    // İkinci yüz, sonradan tanımlanan vertex'lere göre çözülür.
    const auto mesh = mustParse("v 0 0 0\nv 1 0 0\nv 0 1 0\nf -3 -2 -1\n"
                                "v 5 5 5\nv 6 5 5\nv 5 6 5\nf -3 -2 -1\n");
    ASSERT_EQ(mesh.faceCount(), 2u);
    EXPECT_EQ(mesh.faces[0], (std::array<std::uint32_t, 3>{0, 1, 2}));
    EXPECT_EQ(mesh.faces[1], (std::array<std::uint32_t, 3>{3, 4, 5}));
}

TEST(ObjParse, PositiveForwardReferenceIsAccepted) {
    const auto mesh = mustParse("f 1 2 3\nv 0 0 0\nv 1 0 0\nv 0 1 0\n");
    ASSERT_EQ(mesh.faceCount(), 1u);
    EXPECT_EQ(mesh.faces[0], (std::array<std::uint32_t, 3>{0, 1, 2}));
}

TEST(ObjParse, UnsupportedDirectivesAreIgnored) {
    const std::string noisy =
        "# comment\n\nmtllib a.mtl\no thing\ng group\ns off\nusemtl red\n"
        "vt 0 0\nvn 0 0 1\nvp 0.5\n" + std::string(kCubeVertices) +
        "l 1 2\np 3\ncstype bspline\n" + kCubeQuads;
    EXPECT_EQ(mustParse(noisy).faces, mustParse(cubeQuadsObj()).faces);
}

TEST(ObjParse, InlineCommentsAndExtraVertexColumns) {
    const auto mesh = mustParse("v 0 0 0 1.0 # w\nv 1 0 0 0.2 0.4 0.6\nv 0 1 0\nf 1 2 3 # tri\n");
    ASSERT_EQ(mesh.vertexCount(), 3u);
    EXPECT_EQ(mesh.vertices[1], (Vec3d{1, 0, 0}));
    EXPECT_EQ(mesh.faceCount(), 1u);
}

TEST(ObjParse, WhitespaceVariantsGiveTheSameResult) {
    const auto reference = mustParse(cubeQuadsObj());

    std::string crlf;
    for (char c : cubeQuadsObj()) {
        if (c == '\n') crlf += '\r';
        crlf += c;
    }
    EXPECT_EQ(mustParse(crlf).faces, reference.faces);
    EXPECT_EQ(mustParse(crlf).vertices, reference.vertices);

    // Tab, fazla boşluk, satır başı boşluğu, sonda boş satırlar, son satırda \n yok.
    const auto messy = mustParse("  v\t0   0 0\nv 1 0 0\n\n\nv 1 1 0\n\t v 0 1 0 \nf 1\t2  3  4");
    EXPECT_EQ(messy.faceCount(), 2u);

    // BOM.
    EXPECT_EQ(mustParse("\xEF\xBB\xBF" + cubeQuadsObj()).faces, reference.faces);
}

TEST(ObjParse, BackslashJoinsLines) {
    const auto mesh = mustParse("v 0 0 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\nf 1 2 \\\n3 \\\n   4\n");
    EXPECT_EQ(mesh.faceCount(), 2u);
    // Dosyanın son satırındaki \ birleştirecek bir şey bulamaz, sorun çıkarmaz.
    EXPECT_EQ(mustParse("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3 \\").faceCount(), 1u);
}

TEST(ObjParse, NumberFormats) {
    const auto mesh = mustParse("v +1.5 -2e-1 .5\nv 1e3 0 0\nv 0 -0.0 0\nf 1 2 3\n");
    EXPECT_EQ(mesh.vertices[0], (Vec3d{1.5, -0.2, 0.5}));
    EXPECT_EQ(mesh.vertices[1], (Vec3d{1000.0, 0.0, 0.0}));
}

TEST(ObjParse, UnreferencedVerticesAreKeptButDoNotStretchTheBoundingBox) {
    const auto a = analyze(mustParse(cubeQuadsObj() + "v 100 100 100\n"));
    EXPECT_EQ(a.mesh.vertexCount(), 9u);
    EXPECT_EQ(metric(a.stats, "bbox_max_x"), 1.0);
    EXPECT_EQ(metric(a.stats, "bbox_max_z"), 1.0);
    expectUnitCube(a);
}

TEST(ObjParse, RepeatedIndexIsAcceptedAndValidationFlagsTheCollapsedTriangle) {
    const auto a = analyze(mustParse("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf 1 1 2\n"));
    EXPECT_EQ(a.mesh.faceCount(), 2u);
    EXPECT_EQ(metric(a.valid, "degenerate_triangle_count"), 1.0);
}

TEST(ObjParse, DuplicatePositionsAreWeldedByTheTopologyNotByTheImporter) {
    // İki üçgen aynı kenarı ayrı vertex'lerle yazıyor: importer birleştirmez, topoloji birleştirir.
    const auto mesh = mustParse("v 0 0 0\nv 1 0 0\nv 0 1 0\nv 1 0 0\nv 1 1 0\nv 0 1 0\n"
                                "f 1 2 3\nf 4 5 6\n");
    EXPECT_EQ(mesh.vertexCount(), 6u);
    const auto a = analyze(mesh);
    EXPECT_EQ(metric(a.stats, "welded_vertex_count"), 4.0);
    EXPECT_EQ(metric(a.valid, "duplicate_vertex_count"), 2.0);
}

TEST(ObjParse, ManyFaces) {
    std::ostringstream o;
    const int n = 20000;
    for (int i = 0; i <= n; ++i) o << "v " << i << " 0 0\nv " << i << " 1 0\n";
    for (int i = 0; i < n; ++i) {
        const int a = 2 * i + 1;
        o << "f " << a << " " << a + 2 << " " << a + 3 << " " << a + 1 << "\n";
    }
    const auto mesh = mustParse(o.str());
    EXPECT_EQ(mesh.faceCount(), 2u * static_cast<std::size_t>(n));
}

// --- hatalar ---

TEST(ObjParse, ErrorsCarryTheLineNumber) {
    struct Case {
        std::string text;
        std::string expectedLine;
        std::string expectedWhat;
    } cases[] = {
        {"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 0\n", "line 4", "index 0"},
        {"v 0 0 0\nv 1 0 0\nv 0 1 0\n\nf 1 2\n", "line 5", "at least 3"},
        {"v 0 0\nv 1 0 0\n", "line 1", "3 coordinates"},
        {"v 0 0 0\nv 1 abc 0\n", "line 2", "'abc'"},
        {"v 0 0 nan\n", "line 1", "non-finite"},
        {"v 0 0 inf\n", "line 1", "non-finite"},
        {"v 0 0 1e999\n", "line 1", "non-finite"},
        {"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 x 3\n", "line 4", "invalid vertex reference 'x'"},
        {"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 /2 3\n", "line 4", "invalid vertex reference"},
        {"v 0 0 0\nv 1 0 0\nv 0 1 0\nf -4 -2 -1\n", "line 4", "before the first vertex"},
        {"v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\nf 1 2 9\n", "line 5", "out of range"},
    };
    for (const auto& c : cases) {
        const Error e = mustFail(c.text);
        EXPECT_EQ(e.code, ErrorCode::MalformedFile) << c.text;
        EXPECT_NE(e.message.find("OBJ, line"), std::string::npos) << e.message;
        EXPECT_NE(e.message.find(c.expectedLine), std::string::npos) << c.text << " -> " << e.message;
        EXPECT_NE(e.message.find(c.expectedWhat), std::string::npos) << c.text << " -> " << e.message;
    }
}

TEST(ObjParse, OutOfRangeReportsTheWorstOffendingLine) {
    const Error e = mustFail("v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 4\nf 1 2 3\nf 1 2 7\nf 1 2 5\n");
    EXPECT_NE(e.message.find("line 6"), std::string::npos) << e.message;
    EXPECT_NE(e.message.find("index 7"), std::string::npos) << e.message;
}

TEST(ObjParse, NoFacesIsEmptyMesh) {
    EXPECT_EQ(mustFail("v 0 0 0\nv 1 0 0\nv 0 1 0\n").code, ErrorCode::EmptyMesh);
}

TEST(ObjParse, NotAnObjFileIsMalformed) {
    EXPECT_EQ(mustFail("").code, ErrorCode::MalformedFile);
    EXPECT_EQ(mustFail("# only a comment\n").code, ErrorCode::MalformedFile);
    EXPECT_EQ(mustFail("hello world\nthis is not a mesh\n").code, ErrorCode::MalformedFile);
    EXPECT_EQ(mustFail(std::string("\x00\x01\x02\x03", 4)).code, ErrorCode::MalformedFile);
}

// --- dosyalar ---

TEST(ObjLoad, MissingFile) {
    auto m = loadObj(dataFile("does_not_exist.obj"));
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::FileNotFound);
}

TEST(ObjLoad, EveryCubeFileIsTheSameUnitCube) {
    for (const char* name : {"cube_quads.obj", "cube_negative.obj", "cube_full_syntax.obj"}) {
        auto m = loadObj(dataFile(name));
        ASSERT_TRUE(m.has_value()) << name << ": " << (m ? "" : m.error().message);
        EXPECT_EQ(m->vertexCount(), 8u) << name;
        EXPECT_EQ(m->faceCount(), 12u) << name;
        expectUnitCube(analyze(*m));
    }
}

TEST(ObjLoad, ObjCubeAndStlCubeAgreeAfterTopology) {
    auto obj = loadObj(dataFile("cube_quads.obj"));
    auto stl = loadStl(dataFile("cube_binary.stl"));
    ASSERT_TRUE(obj.has_value());
    ASSERT_TRUE(stl.has_value());
    // Ham hâl farklı (8 paylaşımlı vertex, 36 çorba vertex) ama topoloji aynı.
    EXPECT_EQ(obj->vertexCount(), 8u);
    EXPECT_EQ(stl->vertexCount(), 36u);
    const auto a = analyze(*obj);
    const auto b = analyze(*stl);
    for (const char* name : {"welded_vertex_count", "edge_count", "surface_area", "signed_volume"}) {
        EXPECT_DOUBLE_EQ(metric(a.stats, name), metric(b.stats, name)) << name;
    }
}

TEST(ObjLoad, OpenCubeHasTheSameFourBoundaryEdgesAsTheStlVersion) {
    auto m = loadObj(dataFile("open_cube.obj"));
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->faceCount(), 10u);
    const auto a = analyze(*m);
    EXPECT_EQ(metric(a.valid, "boundary_edge_count"), 4.0);
    EXPECT_EQ(a.valid.status, AnalysisStatus::Warnings);
    EXPECT_EQ(a.stats.status, AnalysisStatus::Warnings);   // volume_unreliable
}
