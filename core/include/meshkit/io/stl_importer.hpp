#pragma once
#include <filesystem>
#include <string_view>

#include "meshkit/mesh/triangle_mesh.hpp"
#include "meshkit/report/result.hpp"

namespace meshkit {

enum class StlFormat { Ascii, Binary };

// Format tespiti. Başlığa ("solid" ile başlıyor mu) GÜVENİLMEZ, çünkü bazı CAD
// programları binary STL başlığını "solid" ile yazar. Önce dosya boyutu kontrol
// edilir: boyut == 84 + 50 * üçgen_sayısı ise binary'dir. Değilse ve metin
// "solid" ile başlıyorsa ASCII kabul edilir.
Result<StlFormat> detectStlFormat(std::string_view bytes);

// Bellekteki STL baytlarını ayrıştırır. Normaller dosyadan okunmaz (sonradan
// vertex'lerden hesaplanır). NaN/Inf içeren koordinatlar MalformedFile döner.
// ASCII: ilk "solid ... endsolid" bloğu okunur, anahtar kelimeler büyük/küçük
// harfe duyarsızdır, CRLF ve "+1.0e+00" gibi sayılar desteklenir.
Result<TriangleMesh> parseStl(std::string_view bytes);

// Dosyadan okur ve parseStl çağırır.
Result<TriangleMesh> loadStl(const std::filesystem::path& path);

} // namespace meshkit
