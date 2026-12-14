#include <gtest/gtest.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <limits>
#include <sstream>
#include <string>
#include <vector>

#include "meshkit/io/stl_importer.hpp"

using namespace meshkit;

namespace {

using Tri = std::array<float, 9>;   // x0 y0 z0 x1 y1 z1 x2 y2 z2

// tools/gen_test_data.py ile ayni birim kup (dis normale bakan, CCW)
std::vector<Tri> cubeTris() {
    const float v[8][3] = {{0, 0, 0}, {1, 0, 0}, {1, 1, 0}, {0, 1, 0},
                           {0, 0, 1}, {1, 0, 1}, {1, 1, 1}, {0, 1, 1}};
    const int f[12][3] = {{0, 3, 2}, {0, 2, 1}, {4, 5, 6}, {4, 6, 7}, {0, 1, 5}, {0, 5, 4},
                          {3, 7, 6}, {3, 6, 2}, {0, 4, 7}, {0, 7, 3}, {1, 2, 6}, {1, 6, 5}};
    std::vector<Tri> out;
    for (const auto& face : f) {
        Tri t{};
        for (int k = 0; k < 3; ++k)
            for (int c = 0; c < 3; ++c) t[static_cast<std::size_t>(k * 3 + c)] = v[face[k]][c];
        out.push_back(t);
    }
    return out;
}

std::string makeBinaryStl(const std::vector<Tri>& tris, std::string header = "binary stl") {
    std::string out(80, '\0');
    std::copy_n(header.begin(), std::min<std::size_t>(header.size(), 80), out.begin());
    const auto n = static_cast<std::uint32_t>(tris.size());
    out.append(reinterpret_cast<const char*>(&n), 4);
    for (const Tri& t : tris) {
        out.append(12, '\0');   // normal
        out.append(reinterpret_cast<const char*>(t.data()), 36);
        out.append(2, '\0');    // attribute
    }
    return out;
}

std::string makeAsciiStl(const std::vector<Tri>& tris, const std::string& eol = "\n",
                         bool upper = false, const std::string& name = "unit cube") {
    auto kw = [&](std::string s) {
        if (upper) std::transform(s.begin(), s.end(), s.begin(), ::toupper);
        return s;
    };
    std::ostringstream o;
    o << std::setprecision(9);
    o << kw("solid") << " " << name << eol;
    for (const Tri& t : tris) {
        o << "  " << kw("facet normal") << " 0 0 0" << eol;
        o << "    " << kw("outer loop") << eol;
        for (int k = 0; k < 3; ++k) {
            o << "      " << kw("vertex") << " " << t[static_cast<std::size_t>(k * 3)] << " "
              << t[static_cast<std::size_t>(k * 3 + 1)] << " "
              << t[static_cast<std::size_t>(k * 3 + 2)] << eol;
        }
        o << "    " << kw("endloop") << eol;
        o << "  " << kw("endfacet") << eol;
    }
    o << kw("endsolid") << " " << name << eol;
    return o.str();
}

double signedVolume(const TriangleMesh& m) {
    double v = 0.0;
    for (const auto& f : m.faces) {
        v += dot(m.vertices[f[0]], cross(m.vertices[f[1]], m.vertices[f[2]]));
    }
    return v / 6.0;
}

void expectUnitCube(const TriangleMesh& m) {
    EXPECT_EQ(m.faceCount(), 12u);
    EXPECT_EQ(m.vertexCount(), 36u);   // STL: ucgen basina 3 vertex, welding yok
    for (const auto& v : m.vertices) {
        EXPECT_GE(v.x, 0.0); EXPECT_LE(v.x, 1.0);
        EXPECT_GE(v.y, 0.0); EXPECT_LE(v.y, 1.0);
        EXPECT_GE(v.z, 0.0); EXPECT_LE(v.z, 1.0);
    }
    // Yonlendirme dogru okunduysa isaretli hacim +1 cikar
    EXPECT_NEAR(signedVolume(m), 1.0, 1e-12);
}

const std::string kData = MESHKIT_TEST_DATA_DIR;

} // namespace

// ------------------------------------------------------------- detection ---

TEST(StlDetect, BinaryDetectedBySize) {
    auto f = detectStlFormat(makeBinaryStl(cubeTris()));
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(*f, StlFormat::Binary);
}

TEST(StlDetect, BinaryWithSolidHeaderIsStillBinary) {
    auto f = detectStlFormat(makeBinaryStl(cubeTris(), "solid exported by some CAD tool"));
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(*f, StlFormat::Binary);
}

TEST(StlDetect, AsciiDetected) {
    auto f = detectStlFormat(makeAsciiStl(cubeTris()));
    ASSERT_TRUE(f.has_value());
    EXPECT_EQ(*f, StlFormat::Ascii);
}

TEST(StlDetect, GarbageIsMalformed) {
    auto f = detectStlFormat(std::string(200, 'x'));
    ASSERT_FALSE(f.has_value());
    EXPECT_EQ(f.error().code, ErrorCode::MalformedFile);
}

TEST(StlDetect, EmptyInputIsMalformed) {
    auto f = detectStlFormat("");
    ASSERT_FALSE(f.has_value());
    EXPECT_EQ(f.error().code, ErrorCode::MalformedFile);
}

// --------------------------------------------------------------- parsing ---

TEST(StlParse, BinaryCube) {
    auto m = parseStl(makeBinaryStl(cubeTris()));
    ASSERT_TRUE(m.has_value());
    expectUnitCube(*m);
}

TEST(StlParse, AsciiCube) {
    auto m = parseStl(makeAsciiStl(cubeTris()));
    ASSERT_TRUE(m.has_value());
    expectUnitCube(*m);
}

TEST(StlParse, AsciiAndBinaryGiveIdenticalMesh) {
    auto a = parseStl(makeAsciiStl(cubeTris()));
    auto b = parseStl(makeBinaryStl(cubeTris()));
    ASSERT_TRUE(a.has_value());
    ASSERT_TRUE(b.has_value());
    EXPECT_EQ(a->vertices, b->vertices);
    EXPECT_EQ(a->faces, b->faces);
}

TEST(StlParse, FacesIndexTheirOwnVertices) {
    auto m = parseStl(makeBinaryStl(cubeTris()));
    ASSERT_TRUE(m.has_value());
    for (std::size_t i = 0; i < m->faces.size(); ++i) {
        EXPECT_EQ(m->faces[i][0], 3 * i);
        EXPECT_EQ(m->faces[i][1], 3 * i + 1);
        EXPECT_EQ(m->faces[i][2], 3 * i + 2);
    }
}

TEST(StlParse, AsciiCrlfUppercaseAndSolidNameWithSpaces) {
    auto m = parseStl(makeAsciiStl(cubeTris(), "\r\n", true, "my part v2 (final)"));
    ASSERT_TRUE(m.has_value());
    expectUnitCube(*m);
}

TEST(StlParse, AsciiPlusSignsAndExponents) {
    const std::string s =
        "solid t\n"
        "facet normal 0.0E+00 0.0e0 +1.0\n"
        " outer loop\n"
        "  vertex +0.0e+00 0 0\n"
        "  vertex 1.5E+00 0 0\n"
        "  vertex 0 2.5e-1 0\n"
        " endloop\n"
        "endfacet\n"
        "endsolid t\n";
    auto m = parseStl(s);
    ASSERT_TRUE(m.has_value());
    ASSERT_EQ(m->faceCount(), 1u);
    EXPECT_DOUBLE_EQ(m->vertices[1].x, 1.5);
    EXPECT_DOUBLE_EQ(m->vertices[2].y, 0.25);
}

TEST(StlParse, AsciiMissingEndsolidIsAccepted) {
    std::string s = makeAsciiStl(cubeTris());
    s.erase(s.rfind("endsolid"));
    auto m = parseStl(s);
    ASSERT_TRUE(m.has_value());
    EXPECT_EQ(m->faceCount(), 12u);
}

TEST(StlParse, TruncatedBinaryIsMalformed) {
    std::string b = makeBinaryStl(cubeTris());
    b.resize(b.size() - 10);
    auto m = parseStl(b);
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
}

TEST(StlParse, TruncatedBinaryWithSolidHeaderIsMalformed) {
    std::string b = makeBinaryStl(cubeTris(), "solid exported by some CAD tool");
    b.resize(b.size() - 10);
    auto m = parseStl(b);
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
}

TEST(StlParse, BinaryWithZeroTrianglesIsEmptyMesh) {
    auto m = parseStl(makeBinaryStl({}));
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::EmptyMesh);
}

TEST(StlParse, AsciiWithZeroFacetsIsEmptyMesh) {
    auto m = parseStl("solid empty\nendsolid empty\n");
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::EmptyMesh);
}

TEST(StlParse, BinaryNaNIsMalformed) {
    auto tris = cubeTris();
    tris[3][4] = std::numeric_limits<float>::quiet_NaN();
    auto m = parseStl(makeBinaryStl(tris));
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
}

TEST(StlParse, AsciiNaNIsMalformed) {
    const std::string s =
        "solid t\nfacet normal 0 0 1\nouter loop\n"
        "vertex nan 0 0\nvertex 1 0 0\nvertex 0 1 0\n"
        "endloop\nendfacet\nendsolid t\n";
    auto m = parseStl(s);
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
}

TEST(StlParse, AsciiIncompleteFacetReportsFacetNumber) {
    const std::string s =
        "solid t\n"
        "facet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nvertex 0 1 0\nendloop\nendfacet\n"
        "facet normal 0 0 1\nouter loop\nvertex 0 0 0\nvertex 1 0 0\nendloop\nendfacet\n"
        "endsolid t\n";
    auto m = parseStl(s);
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
    EXPECT_NE(m.error().message.find("facet 2"), std::string::npos) << m.error().message;
}

TEST(StlParse, AsciiGarbageAfterSolidIsMalformed) {
    auto m = parseStl("solid t\nhello world\n");
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
}

// ------------------------------------------------------------ file loading ---

TEST(StlLoad, MissingFile) {
    auto m = loadStl(kData + "/does_not_exist.stl");
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::FileNotFound);
}

TEST(StlLoad, DirectoryIsNotAFile) {
    auto m = loadStl(kData);
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::FileReadFailed);
}

TEST(StlLoad, AsciiCubeFile) {
    auto m = loadStl(kData + "/cube_ascii.stl");
    ASSERT_TRUE(m.has_value()) << m.error().message;
    expectUnitCube(*m);
}

TEST(StlLoad, BinaryCubeFile) {
    auto m = loadStl(kData + "/cube_binary.stl");
    ASSERT_TRUE(m.has_value()) << m.error().message;
    expectUnitCube(*m);
}

TEST(StlLoad, BinaryFileWithSolidHeader) {
    auto m = loadStl(kData + "/bad_header_solid.stl");
    ASSERT_TRUE(m.has_value()) << m.error().message;
    expectUnitCube(*m);
}
