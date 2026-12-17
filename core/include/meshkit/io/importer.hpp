#pragma once
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include "meshkit/mesh/triangle_mesh.hpp"
#include "meshkit/report/result.hpp"

namespace meshkit {

// Bir dosya biçiminin okuyucusu. Arayüzü iki gerçek kullanım (STL ve OBJ) belirledi: biçime
// özgü olan yalnızca baytların ayrıştırılmasıdır, dosyayı okumak ortaktır.
class IMeshImporter {
public:
    virtual ~IMeshImporter() = default;

    // Kısa ad, örneğin "STL".
    virtual std::string name() const = 0;

    // Bu biçimin dosya uzantıları: küçük harf, noktalı (".stl").
    virtual std::vector<std::string> extensions() const = 0;

    // Bellekteki baytları ayrıştırır.
    virtual Result<TriangleMesh> parse(std::string_view bytes) const = 0;

    // Dosyayı okur ve parse çağırır (bütün biçimler için aynı).
    Result<TriangleMesh> load(const std::filesystem::path& path) const;
};

class StlImporter final : public IMeshImporter {
public:
    std::string name() const override { return "STL"; }
    std::vector<std::string> extensions() const override { return {".stl"}; }
    Result<TriangleMesh> parse(std::string_view bytes) const override;
};

class ObjImporter final : public IMeshImporter {
public:
    std::string name() const override { return "OBJ"; }
    std::vector<std::string> extensions() const override { return {".obj"}; }
    Result<TriangleMesh> parse(std::string_view bytes) const override;
};

// Uzantıya (büyük/küçük harf fark etmez) göre importer. Tanınmayan uzantıda nullptr.
// Dönen işaretçi programın ömrü boyunca geçerlidir.
const IMeshImporter* findImporter(const std::filesystem::path& path);

// Desteklenen uzantılar, örneğin {".stl", ".obj"}.
std::vector<std::string> supportedExtensions();

// Uzantıdan biçimi seçip yükler. Uzantı tanınmıyorsa ErrorCode::UnsupportedFormat döner ve
// mesaj desteklenen uzantıları sayar. İçerik tahmini yapılmaz: dosya adı uzantısı karar verir.
Result<TriangleMesh> loadMesh(const std::filesystem::path& path);

} // namespace meshkit
