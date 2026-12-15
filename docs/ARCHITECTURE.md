# Mimari: meshkit nasıl çalışıyor

Bu belge projenin ne yaptığını ve nasıl yaptığını anlatır. Kodu okurken kaybolursan buradan başla. Güncel durum ve sıradaki işler için [ROADMAP.md](ROADMAP.md) dosyasına bak.

Not: bu belge Slice 4 bitmiş haliyle yazıldı (STL importer, topoloji, statistics çalışıyor). Validation henüz yok.

## 1. Büyük resim

Bir dosya şu yoldan geçer:

```mermaid
flowchart LR
    A["STL dosyası"] --> B["loadStl / parseStl"]
    B --> C["TriangleMesh<br/>(ham üçgen çorbası)"]
    C --> D["buildTopology"]
    D --> E["MeshTopology<br/>(birleşik vertex + kenar tablosu)"]
    C --> F["IAnalysis"]
    E --> F
    F --> G["AnalysisResult<br/>(Metric + Issue)"]
    G --> H["meshcheck: metin çıktısı"]
    G -.-> I["JSON çıktısı (planlı)"]
```

Özetle:

1. **İçe aktarma** dosyayı okur ve ham `TriangleMesh` üretir.
2. **Topoloji** hangi vertex'lerin aslında aynı nokta olduğunu ve hangi yüzlerin hangi kenarı paylaştığını bulur.
3. **Analizler** mesh'i ve topolojiyi salt okunur kullanır, sonuçları `AnalysisResult` olarak verir.
4. **CLI** sonucu yazdırır.

Hiçbir adım bir önceki adımın verisini değiştirmez. Mesh yüklendikten sonra hep aynı kalır.

## 2. Modüller ve bağımlılıklar

| Modül | CMake hedefi | Klasör | Ne yapar |
|---|---|---|---|
| report | `meshkit_report` (INTERFACE) | `report/` | `Result<T>`, `Error`, `Issue`, `Metric`, `AnalysisResult`, `Report`. Mesh'i bilmez. |
| core | `meshkit_core` (STATIC) | `core/` | `Vec3`, `TriangleMesh`, STL importer, `buildTopology`, analizler |
| cli | `meshcheck` | `cli/` | Komut satırı aracı |
| tests | `meshkit_tests` | `tests/` | GoogleTest |

Bağımlılık tek yönlü: `cli` → `core` → `report`. `report` hiçbir şeye bağlı değil (sadece `tl::expected`).

**Neden `report` ayrı?** Sonuç formatı mesh'ten bağımsız olsun diye. İleride CFD solver'ın kendi residual ve hata normlarını aynı `Metric`/`Issue` yapısıyla raporlaması için solver'ın yalnızca `meshkit_report`'u bağlaması yeter, mesh kodunu çekmesi gerekmez.

## 3. Veri modeli

### `TriangleMesh` (ham veri)

```cpp
struct TriangleMesh {
    std::vector<Vec3d> vertices;
    std::vector<std::array<uint32_t, 3>> faces;   // vertices'e indeks
};
```

STL'de her üçgen kendi 3 vertex'ini taşır. Yani küp (12 üçgen) 36 vertex ile yüklenir, ama gerçekte 8 köşesi vardır. Bu "üçgen çorbası" (triangle soup) halidir. Importer'ın verdiği hal korunur, hiçbir şey birleştirilmez ve düzeltilmez.

### `MeshTopology` (türetilmiş bilgi)

| Alan | Anlamı |
|---|---|
| `weldedIndex[i]` | ham vertex `i` → birleşik vertex indeksi |
| `representative[w]` | birleşik vertex `w`'nin konumunu veren ilk ham vertex |
| `faces[f]` | yüz `f`, birleşik indekslerle |
| `edges[e]` | kenar `e` = `{a, b}`, `a < b` |
| `edgeUses` + `edgeUseOffsets` | kenar `e`'yi kullanan yüzler: `{face, forward}` (CSR düzeni) |
| `faceEdges[f][k]` | yüz `f`'nin `k`. kenarının indeksi |
| `weldTolerance` | kullanılan mutlak tolerans |

Konum gerektiğinde `mesh.vertices[topology.representative[w]]` ile alınır. Welding kaynak koordinatları kaydırmaz.

### Sonuç tipleri (`report/`)

- `Metric`: `{name, value, unit}`. Örnek: `surface_area = 6 model_units^2`.
- `Issue`: `{code, severity, message, location}`. `code` makine okur (`"volume_unreliable"`), `message` insan okur.
- `AnalysisResult`: bir analizin metric'leri, issue'ları, durumu (`Passed`, `Warnings`, ...) ve süresi.
- `Report`: bir dosya için birden çok sonucu toplar (JSON çıktısı için hazır, henüz kullanılmıyor).

## 4. Nasıl çalışıyor: birim küp örneği

Aynı küp üzerinden hangi adımda ne olduğunu izleyelim.

### 4.1 İçe aktarma (`core/src/stl_importer.cpp`)

Binary STL şu düzende: 80 bayt başlık, 4 bayt üçgen sayısı `n`, sonra her üçgen için 50 bayt (12 normal, 36 vertex, 2 attribute).

**Format tespiti:** dosya boyutu `84 + 50 × n` ise binary'dir. Başlığa bakılmaz, çünkü bazı CAD programları binary dosyanın başlığını `solid` ile yazar ve ASCII'ye benzetir. Boyut tutmazsa ve metin `solid` ile başlıyorsa ASCII sayılır, hiçbiri değilse `MalformedFile` döner.

Küp için: 12 üçgen × 3 = **36 ham vertex**, 12 yüz. Dosyadaki normaller okunmaz, gerekirse vertex'lerden hesaplanır.

### 4.2 Welding (`core/src/topology.cpp`)

Amaç: aynı noktadaki 36 vertex'i 8'e indirmek.

1. **Tolerans** = `1e-6 × bbox köşegeni`. Küpte köşegen √3 olduğu için ≈ 1.7e-6. Mutlak bir epsilon kullanılmaz, çünkü 1 mm'lik ve 1 km'lik modelde aynı sayı anlamsız olurdu.
2. **Uzamsal hash grid:** uzay, kenarı toleransın 16 katı olan hücrelere bölünür. Her vertex için yalnızca çevresindeki birkaç hücreye bakılır. Hepsini hepsiyle karşılaştırmak (O(n²)) 3 milyon vertex'te çok yavaş olurdu.
3. **Açgözlü birleştirme:** vertex'ler sırayla gezilir. Tolerans içinde mevcut bir birleşik vertex varsa en yakınına eşlenir, yoksa yeni birleşik vertex olur. Birleşik vertex'in konumu, onu yaratan ilk ham vertex'in konumudur.

Sonuç: `weldedIndex` 36 elemanlı, `representative` 8 elemanlı.

### 4.3 Kenar tablosu

1. Her yüz için 3 kenar çıkarılır. Kenar `(küçük_indeks, büyük_indeks)` olarak kaydedilir, böylece `A→B` ve `B→A` aynı kenar sayılır.
2. Hepsi sıralanır ve aynı kenarı kullananlar gruplanır.
3. Her kullanım için `forward` saklanır: yüz kenarı `a→b` yönünde mi dolaşıyor?

Küpte: **18 kenar**, her biri tam **2 yüz** tarafından kullanılıyor ve iki kullanım **zıt yönlü**. Bu "kapalı ve tutarlı yönlü yüzey"in imzasıdır:

- Bir kenarda 1 kullanım varsa mesh orada açıktır (boundary edge).
- 3 veya daha fazla varsa non-manifold'dur.
- 2 kullanım aynı yöndeyse iki yüzden birinin yönü ters (winding tutarsız).

Kontrol: Euler karakteristiği `V − E + F = 8 − 18 + 12 = 2`. Küre benzeri her kapalı yüzeyde 2 çıkar. Testler bunu kontrol eder.

İki köşesi birleşme sonrası aynı noktaya düşen yüz "çökmüş" (collapsed) sayılır ve kenar tablosuna hiç girmez. `isCollapsed(f)` ile sorulur.

### 4.4 İstatistikler (`core/src/statistics.cpp`)

- **Yüzey alanı:** her üçgenin alanı `½ · |(b−a) × (c−a)|`, hepsi toplanır. Küp: 6.
- **İşaretli hacim:** her üçgen ile bir referans noktası bir tetrahedron oluşturur. Tetrahedronların işaretli hacimleri toplanır: `V = (1/6) · Σ dot(a, cross(b, c))` (köşeler referans noktasına göre). Kapalı ve tutarlı yönlü bir yüzeyde dışa bakan yüzler pozitif, referansın arkasındakiler negatif katkı verir ve toplam gerçek hacmi verir. Küp: 1.
- **Referans noktası bbox merkezidir.** Orijin seçilseydi, orijinden çok uzak bir modelde çok büyük ve birbirini götüren terimler yuvarlama hatası üretirdi.
- **Toplama Neumaier telafilidir:** milyonlarca küçük terimi toplarken hata birikmez.

**Hacim ne zaman raporlanır?** Mesh kapalı (hiç boundary yok), manifold (3+ kullanımlı kenar yok) ve tutarlı yönlü ise. Aksi halde `signed_volume` metric'i eklenmez, yerine `volume_unreliable` uyarısı gelir. Açık bir mesh'te sonuç referans noktasına göre değişirdi, yani sayı anlamsız olurdu. Hacim negatifse yüzler içe bakıyordur: `negative_volume` uyarısı.

## 5. Hata yönetimi, iptal ve ilerleme

Beklenen hatalar istisna değil, `Result<T>` olarak döner (şimdilik `tl::expected`, C++23'te `std::expected`).

| `ErrorCode` | Ne zaman |
|---|---|
| `FileNotFound`, `FileReadFailed` | dosya yok / okunamadı |
| `MalformedFile` | bozuk, kesik, NaN/Inf içeren STL; geçersiz indeks |
| `UnsupportedFormat` | 32-bit indekse sığmayacak kadar büyük |
| `EmptyMesh` | sıfır üçgen |
| `Cancelled` | `stop_token` ile iptal edildi |
| `Internal` | geçersiz tolerans, topoloji ile mesh uyuşmuyor |

Her analiz `AnalysisContext{mesh, topology, stop, progress}` alır. Uzun döngüler her 65.536 yüzde bir iptali kontrol eder ve ilerlemeyi bildirir. CLI bunları boş bırakır. İleride görüntüleyici analizi `std::jthread` ile çalıştırıp UI'ı dondurmadan ilerleme çubuğu gösterecek.

## 6. İlk karar belgesi ile uygulama arasındaki farklar

İlk mimari karar belgesinde (repo dışında) yazanlarla bugünkü kod arasında bilinçli sapmalar var:

| Başlangıç kararı | Şimdi | Neden |
|---|---|---|
| C++23 + `std::expected` | C++20 + `tl::expected` | Standart kütüphane desteği derleyiciye ve platforma göre değişiyor. Geçiş tek bir alias değişikliği (`result.hpp`). |
| Dahili birim metre (SI) | Birimsiz `model_units` | STL/OBJ'de birim bilgisi yok. Birim bilinmiyorsa "metre" demek yalan olur. Kullanıcı seçimli ölçek çarpanı sonra eklenebilir. |
| Ortak `Geometry` arayüzü ve hiyerarşi | Yalnızca `TriangleMesh` | İkinci tür gelmeden arayüzün neye ihtiyacı olduğu bilinmez. Erken soyutlama kaçınıldı. |
| `meshId` / `meshVersion` | Yok | Mesh yüklendikten sonra değişmiyor (immutable). Düzenleme/onarım gelince eklenecek. |
| Assimp, Eigen | Kullanılmıyor | Özel importer'lar yazılıyor, matematik küçük bir `Vec3` ile yetiyor. |
| Önce pencere (dikey dilim 1) | Önce çekirdek + CLI | Sonradan verilen "core-first" kararı: görüntüleyici en sona kaldı. |
| İptal/ilerleme "ileride" | Baştan arayüzde | Sonradan eklemek tüm analizlerin imzasını değiştirmek demek. |
| Adjacency tabloları | Aynı, ama CSR kenar tablosu | Half-edge'e geçiş gerekirse analizler tabloya doğrudan bağımlı değil. |

Değişmeyenler: modüler katmanlı yapı, GoogleTest, AoS ve değer sahipliği, tahribatsız doğrulama, ölçeğe duyarlı tolerans, mesh'ten ayrı sonuç modeli, küçük commit'lerle dikey dilimler.

## 7. Test stratejisi

70 test (Slice 4 sonunda), `ctest --test-dir build` ile çalışır:

| Dosya | Ne test eder |
|---|---|
| `test_vec3.cpp`, `test_result.cpp` | temel matematik, hata tipleri |
| `test_stl_importer.cpp` | format tespiti, ASCII/binary eşitliği, bozuk ve kesik dosyalar, NaN, CRLF, büyük/küçük harf |
| `test_topology.cpp` | küp (8 vertex, 18 kenar, Euler), tolerans ve ölçek bağımsızlığı, açık/ters/non-manifold/çökmüş yüz |
| `test_statistics.cpp` | küp ve tetrahedron (alan, hacim), ölçek, uzak ofset, açık mesh, iptal, ilerleme |

Beklenen değerler bağımsız bilinen geometriden gelir (küp: alan 6, hacim 1; tetrahedron: hacim 1/6), kodun kendi çıktısından değil.

`data/` altındaki küçük STL dosyalarını `tools/gen_test_data.py` üretir. `bad_header_solid.stl` binary olup başlığı `solid` ile başlayan dosyadır (format tespiti tuzağı).

## 8. Sözlük

| Terim | Anlamı |
|---|---|
| Üçgen çorbası (triangle soup) | Her üçgenin kendi vertex'lerini taşıdığı, paylaşım olmayan temsil. STL böyledir. |
| Indexed mesh | Vertex'ler bir listede, yüzler bu listeye indeksle tanımlanır. |
| Welding | Aynı (veya toleransa kadar yakın) konumdaki vertex'leri tek vertex saymak. |
| Kenar (edge) | İki vertex'i bağlayan doğru parçası. Yüzler kenarları paylaşır. |
| Boundary edge | Yalnızca bir yüzün kullandığı kenar. Mesh orada açıktır (delik). |
| Manifold | Her kenarı en fazla 2 yüz kullanır. Gerçek bir katı yüzeyi böyledir. |
| Non-manifold kenar | 3 veya daha fazla yüzün paylaştığı kenar. |
| Winding / yönlendirme | Bir üçgenin köşelerinin sırası (saat yönü / tersi). Normalin hangi yöne baktığını belirler. |
| Tutarlı yönlü | Komşu yüzler ortak kenarı zıt yönde dolaşır, tüm normaller aynı tarafa (hep dışa) bakar. |
| Watertight / kapalı | Hiç boundary edge yok. Hacim ancak böyle tanımlıdır. |
| İşaretli hacim | Yönlendirmeyi hesaba katan hacim. Dışa bakan normallerde pozitif, içe bakanlarda negatif. |
| Çökmüş (degenerate) üçgen | Köşeleri aynı noktaya düşmüş veya alanı sıfır olan üçgen. |
| Euler karakteristiği | `V − E + F`. Kapalı, küre benzeri yüzeyde 2. Delik sayısı arttıkça düşer. |
| bbox | Mesh'i saran eksen hizalı en küçük kutu. |
| CSR | Değişken uzunluklu listeleri tek bir diziye + offset dizisine koyma düzeni (bellek dostu). |
| Model units | Birimi bilinmeyen koordinat birimi. |
