# Web görüntüleyici

Canlı: <https://rengincelik.github.io/meshkit/>

Karar: görüntüleyici web tabanlı. `meshkit_core` WebAssembly'ye derlenir, çizim Three.js ile yapılır.
ROADMAP'teki v1 "GLFW + OpenGL + Dear ImGui" maddesinin yerini alır. Algoritmalar JS'te yeniden
yazılmaz; görülen şey çalışan C++ kodudur.

| Faz | İçerik | Durum |
|---|---|---|
| 0 | WASM denemesi | bitti |
| 1 | Mesh gösterme ve temel istatistikler | bitti |
| 2 | Vertex, kenar, yüz seçimi | bitti |
| 3 | Welding | bitti |
| 4 | Topoloji ve validation vurguları | bitti |
| 5 | Kesit | bitti |

## WASM derlemesi

Emscripten 3.1.58 ile denendi.

```bash
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release -DMESHKIT_BUILD_VIEWER=ON
cmake --build build-wasm -j
ctest --test-dir build-wasm            # testler Node altinda calisir
node build-wasm/meshcheck.js data/cube_binary.stl
```

## Faz 0 sonuçları

- 190 testin hepsi WASM'da geçiyor (native g++ ve clang++'ta da).
- 15 dosyada (`data/` ve sentetik simitler) `meshcheck --json -` çıktısı ve çıkış kodu,
  `elapsedSeconds` dışında native ile aynı.
- `std::stop_token` için `-fexperimental-library` gerekti (`cmake/Emscripten.cmake`).
- Ondalık `std::from_chars` yok; `parseDouble` bu durumda `strtod_l` kullanıyor. 3 milyon rastgele
  girdi iki yolda aynı sonucu verdi.

998.784 üçgen, bulut makinesinde 3 çalışmanın medyanı (süre ±%30 oynayabilir):

| | native | WASM |
|---|---|---|
| binary: toplam | 0,77 s | 0,92 s |
| binary: topoloji | 0,66 s | 0,79 s |

200 bin üçgenlik ASCII dosyada okuma 0,25 s yerine 1,82 s: `strtod` yavaş. Binary dosyalar
etkilenmiyor. Sorun olursa ilk aday daha hızlı bir sayı okuyucu (örneğin `fast_float`).

## Faz 1: mesh gösterme

```bash
python3 -m http.server -d build-wasm/viewer/site 8000   # sonra http://localhost:8000
```

Three.js (0.188.0) jsDelivr'dan yüklenir, bu yüzden internet gerekir. Paketleyici ve npm yok.

```text
dosya -> app.js -> worker.js -> meshkit.wasm (bindings.cpp -> buildScene) -> typed array'ler -> Three.js
```

| Dosya | Görevi |
|---|---|
| `viewer/src/scene.cpp` | core'u çalıştırır, çizilecek tamponları ve rapor JSON'unu üretir. Tarayıcıdan bağımsız; `test_viewer_scene.cpp` native test eder |
| `viewer/wasm/bindings.cpp` | sahneyi JS'e kopyalar |
| `viewer/web/worker.js` | WASM'ı ayrı thread'de çalıştırır; her dosya için yeni worker (iptal ve bellek temizliği) |
| `viewer/web/app.js` | Three.js sahnesi, katmanlar, istatistik paneli |

Kararlar:

- Konumlar bbox merkezine göre `float`: orijinden uzak modellerde hassasiyet kaybolmaz.
- Solid, wireframe ve noktalar tek konum tamponunu paylaşır. Wireframe core'un welded kenar tablosudur.
- Yoğun mesh'te wireframe (100 bin kenardan fazla) ve noktalar (50 bin vertex'ten fazla) kapalı başlar.
- Yalnızca bir şey değişince çizilir.

Chrome'da (yazılım render) denendi: örnekler, sürükle-bırak, bozuk dosya, dar ekran ve 1M üçgenlik
binary dosya (işleme yaklaşık 1,2 s). Gerçek GPU'da akıcılık ölçülmedi.

## Faz 2: seçim

"Click selects" ile yüz, kenar ya da vertex seçilir. Panelde koordinatlar ve komşuluk görünür;
paneldeki numaralar ve sorun listesindeki maddeler tıklanınca o elemana gider. Esc seçimi bırakır.

```text
tıklama -> raycast (JS): hangi yüz, hangi nokta -> worker -> pick() (C++) -> özellikler + çizilecek indeksler
```

Kararlar:

- Özellikler JS'te hesaplanmaz. Worker açık kalır ve mesh ile topolojiyi tutar; her seçim core'a sorulur
  (`viewer/src/inspect.cpp`, native test: `test_viewer_inspect.cpp`).
- Raycast yalnızca yüz bulur; en yakın kenar ve köşeyi C++ seçer. Böylece yalnızca görünen yüzeyden seçilir.
- Çökmüş üçgen tıklanamaz (alanı yok); sorun listesinden seçilir.
- Vertex komşuluğu saklanmaz, her sorguda taranır: O(yüz sayısı).
- BVH yok. 1M üçgende (Chrome, yazılım render) bir tıklamanın sonucu 1 saniyenin altında geldi.

## Faz 3: welding

"Show welding" üçgenleri ayrık gösterip ham vertex'leri sırayla yerine taşır. Sarı: henüz işlenmedi,
yeşil: yeni welded vertex yarattı, turuncu: var olana birleşti. Panelde o adımın kararı, mesafe,
tolerans ve oluşan `weldedIndex` tablosu görünür.

Kararlar:

- Core'a kanca eklenmedi. Welding'in her kararı `weldedIndex` ve `representative` tablolarından geri
  okunur (`viewer/src/weld.cpp`), yeniden hesaplanmaz. Hash grid araması gösterilmez.
- Yeni vertex adımında "Nearest earlier", toleranstan uzak olduğu için birleşilmeyen en yakın adayı
  gösterir; yalnızca gösterilen bölgedeki adaylara bakılır.
- 200 yüzden büyük mesh'te yalnızca seçili yüzün (seçim yoksa 0 numaralı yüzün) çevresi oynatılır.
- "Sample: near miss": bir kopya toleransın içinde (1e-6), biri dışında (5e-6). İkincisi birleşmez.

## Faz 4: topoloji ve validation

Sorunlu kenarlar ve çökmüş üçgenler mesh üzerinde renklenir; lejanttan her tür ayrı açılıp kapanır.
"Colour components" parçaları renklendirir, listedeki parçaya tıklayınca kamera ona gider. Bir kenarın
komşu yüzleri için kenar seçimi kullanılır (Faz 2). "Sample: damaged" bütün türleri içerir.

Kararlar:

- Issue listesi tür başına 100 ile sınırlı olduğundan vurgulama oradan değil, topolojiden yapılır
  (`viewer/src/problems.cpp`).
- Çökmüş üçgen ölçütü ve bağlı parça hesabı `validation.cpp`'den `analysis/classify.hpp`'ye alındı.
  Validation aynı fonksiyonları çağırır; 15 dosyada `meshcheck --json` çıktısı (süreler dışında)
  öncekiyle birebir aynı. `test_viewer_problems.cpp` sayıların metric'lerle tutmasını denetler.
- Sorun katmanları derinlik testi olmadan çizilir: arkada kalan da görünür.
- Animasyon yok: bu aşamada adım adım gösterilecek bir süreç yerine sonuç var.

## Faz 5: kesit

"Show slicing" yüzeyi saydamlaştırır ve eksene dik düzlemi gösterir. Eksen seçilir; konum slider'la,
sayı yazarak ya da "Sweep plane" ile değişir. "Algorithm steps" kesiti baştan oynatır: önce kesilen
üçgenler ve parçaları (yüz sırasıyla), sonra kapanan konturlar. Panelde o adımın kenarları, `da`,
`db`, `t` ve nokta; kontur adımında alan ve uzunluk görünür.

```text
slider -> worker -> slice() (C++) -> sliceMesh(..., &trace) -> düz diziler -> Three.js
```

Kararlar:

- Kesit JS'te hesaplanmaz. `sliceMesh` isteğe bağlı bir `SliceTrace*` alır; `nullptr` iken davranış
  aynıdır. 16 dosyalık bir kümede `--slice` çıktısı, çıkış kodu ve mesajlar öncekiyle aynı kaldı.
- Kontur kapanmazsa hata aynen gösterilir, ama bulunan parçalar çizilir; iki parçaya bağlanmayan
  noktalar kırmızıdır. "Sample: damaged", `z = -0.2`.
- Aynı anda tek kesit isteği gider; slider hızlı oynatılırsa yalnızca en son konum hesaplanır.
- Panel aynı kesiti veren `meshcheck` komutunu yazar.

998 bin üçgenlik simitte bir kesit WASM'da 30-50 ms (bulut makinesi). Gerçek GPU'da akıcılık
ölçülmedi.
