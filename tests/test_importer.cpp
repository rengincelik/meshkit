#include <gtest/gtest.h>

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include "meshkit/io/importer.hpp"

using namespace meshkit;

namespace {

std::string dataFile(const std::string& name) {
    return std::string(MESHKIT_TEST_DATA_DIR) + "/" + name;
}

} // namespace

TEST(Importer, ExtensionsAreMatchedCaseInsensitively) {
    for (const char* name : {"a.stl", "A.STL", "dir.v2/a.Stl"}) {
        const IMeshImporter* i = findImporter(name);
        ASSERT_NE(i, nullptr) << name;
        EXPECT_EQ(i->name(), "STL");
    }
    for (const char* name : {"a.obj", "A.OBJ", "x/y/a.Obj"}) {
        const IMeshImporter* i = findImporter(name);
        ASSERT_NE(i, nullptr) << name;
        EXPECT_EQ(i->name(), "OBJ");
    }
}

TEST(Importer, UnknownExtensionsHaveNoImporter) {
    for (const char* name : {"a.ply", "a", "a.stl.bak", ".stl", "obj", "a.stlx"}) {
        EXPECT_EQ(findImporter(name), nullptr) << name;
    }
}

TEST(Importer, SupportedExtensionsListsEveryFormat) {
    const auto ext = supportedExtensions();
    EXPECT_NE(std::find(ext.begin(), ext.end(), ".stl"), ext.end());
    EXPECT_NE(std::find(ext.begin(), ext.end(), ".obj"), ext.end());
}

TEST(Importer, LoadMeshPicksTheFormatByExtension) {
    auto stl = loadMesh(dataFile("cube_binary.stl"));
    auto obj = loadMesh(dataFile("cube_quads.obj"));
    ASSERT_TRUE(stl.has_value());
    ASSERT_TRUE(obj.has_value());
    EXPECT_EQ(stl->vertexCount(), 36u);
    EXPECT_EQ(obj->vertexCount(), 8u);
}

TEST(Importer, UnsupportedExtensionSaysWhatIsSupported) {
    for (const char* name : {"model.ply", "model"}) {
        auto m = loadMesh(name);
        ASSERT_FALSE(m.has_value()) << name;
        EXPECT_EQ(m.error().code, ErrorCode::UnsupportedFormat);
        EXPECT_NE(m.error().message.find(".stl"), std::string::npos) << m.error().message;
        EXPECT_NE(m.error().message.find(".obj"), std::string::npos) << m.error().message;
    }
    // Uzantı kontrolü dosyaya bakmadan önce yapılır: dosya yok ama hata "desteklenmiyor".
    EXPECT_EQ(loadMesh("nothing.ply").error().code, ErrorCode::UnsupportedFormat);
}

TEST(Importer, LoadMeshOfAMissingFileIsFileNotFound) {
    EXPECT_EQ(loadMesh(dataFile("nope.stl")).error().code, ErrorCode::FileNotFound);
    EXPECT_EQ(loadMesh(dataFile("nope.obj")).error().code, ErrorCode::FileNotFound);
}

TEST(Importer, InterfaceLoadAndParseAgree) {
    const IMeshImporter* obj = findImporter("x.obj");
    ASSERT_NE(obj, nullptr);
    auto fromFile = obj->load(dataFile("cube_quads.obj"));
    ASSERT_TRUE(fromFile.has_value());

    std::ifstream f(dataFile("cube_quads.obj"), std::ios::binary);
    std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    auto fromBytes = obj->parse(bytes);
    ASSERT_TRUE(fromBytes.has_value());
    EXPECT_EQ(fromFile->faces, fromBytes->faces);
    EXPECT_EQ(fromFile->vertices, fromBytes->vertices);
}

TEST(Importer, ContentMustMatchTheExtension) {
    // Bir OBJ'yi .stl diye adlandırmak STL hatası verir; içerik tahmini yapılmaz.
    const auto tmp = std::filesystem::temp_directory_path() / "meshkit_importer_wrong_ext.stl";
    {
        std::ofstream o(tmp);
        o << "v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 3\n";
    }
    auto m = loadMesh(tmp);
    std::filesystem::remove(tmp);
    ASSERT_FALSE(m.has_value());
    EXPECT_EQ(m.error().code, ErrorCode::MalformedFile);
}
