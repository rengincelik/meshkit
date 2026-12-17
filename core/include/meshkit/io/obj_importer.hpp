#pragma once
#include <filesystem>
#include <string_view>

#include "meshkit/mesh/triangle_mesh.hpp"
#include "meshkit/report/result.hpp"

namespace meshkit {

// Wavefront OBJ okuyucu. Yalnızca geometriyi alır: `v` (vertex) ve `f` (yüz).
//
// Desteklenenler
//   v x y z [w | r g b]    İlk üç sayı okunur, sonrası (w ya da renk) yok sayılır.
//   f a b c [d ...]        Köşe başvurusu `a`, `a/t`, `a//n` ya da `a/t/n` olabilir; yalnızca
//                          vertex indeksi `a` okunur ve doğrulanır.
//   Pozitif indeks 1'den başlar. Negatif indeks "şimdiye kadar tanımlanan son vertex'ten geriye
//   doğru"dur (-1 = en son vertex). 0 geçersizdir.
//   Çokgenler (4+ köşe) FAN ile üçgenlenir: (v0, vi, vi+1). Dönüş yönü korunur. Fan yalnızca
//   dışbükey ve düzlemsel çokgenlerde doğrudur; içbükey bir çokgen yanlış üçgenlenir.
//   `#` yorumları, boş satırlar, CRLF, tab, UTF-8 BOM ve satır sonundaki `\` ile satır
//   birleştirme desteklenir.
//
// Yok sayılanlar (hata değil): vt, vn, vp, g, o, s, mg, usemtl, mtllib, l, p ve tanınmayan her
// anahtar kelime. Yani doku, normal, grup, malzeme, çizgi ve nokta bilgisi okunmaz.
//
// Vertex'ler dosyadaki gibi PAYLAŞIMLI kalır (STL'deki gibi üçgen çorbası değil) ve hiçbir yüzün
// kullanmadığı vertex'ler de saklanır; analizler yalnızca yüzlerin kullandığı vertex'lere bakar.
// Pozitif indeks, vertex'ten önce yazılmış bir yüzde de geçerlidir (dosya sonunda kontrol edilir);
// negatif indeks yüzün yazıldığı andaki vertex sayısına göre çözülür.
//
// Hatalar MalformedFile: mesaj "OBJ, line N: ..." biçiminde satır numarası içerir. Yüz yoksa
// EmptyMesh, hiç `v`/`f` satırı yoksa (OBJ değil) MalformedFile döner.
Result<TriangleMesh> parseObj(std::string_view text);

// Dosyadan okur ve parseObj çağırır.
Result<TriangleMesh> loadObj(const std::filesystem::path& path);

} // namespace meshkit
