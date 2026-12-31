# Mimari: meshkit nasıl çalışıyor

Bu belge projenin ne yaptığını ve nasıl yaptığını anlatır. Kodu okurken kaybolursan buradan başla.

## 1. Büyük resim

Bir dosya şu yoldan geçer:

```mermaid
flowchart LR
    A["STL ya da OBJ dosyası"] --> B["loadMesh<br/>(uzantıya göre IMeshImporter)"]
    B --> C["TriangleMesh<br/>(ham mesh)"]
    C --> D["buildTopology"]
    D --> E["MeshTopology<br/>(birleşik vertex + kenar tablosu)"]
    C --> F["IAnalysis<br/>(Statistics, Validation)"]
    E --> F
    F --> G["AnalysisResult<br/>(Metric + Issue)"]
    G --> R["Report<br/>(analizlerin toplamı)"]
    R --> H["meshcheck: metin çıktısı"]
    R --> I["JSON çıktısı<br/>(--json)"]
```

Özetle:

1. **İçe aktarma** dosyayı uzantısına göre bir importer'a verir (`.stl` ya da `.obj`) ve ham `TriangleMesh` üretir.
2. **Topoloji** hangi vertex'lerin aslında aynı nokta olduğunu ve hangi yüzlerin hangi kenarı paylaştığını bulur.
3. **Analizler** mesh'i ve topolojiyi salt okunur kullanır, sonuçları `AnalysisResult` olarak verir.
4. **CLI** analizleri bir `Report`'ta toplar, metin ve/veya JSON olarak yazdırır, sonuca göre çıkış kodunu belirler.

Hiçbir adım bir önceki adımın verisini değiştirmez. Mesh yüklendikten sonra hep aynı kalır.

## 2. Modüller ve bağımlılıklar

| Modül | CMake hedefi | Klasör | Ne yapar |
|---|---|---|---|
| report | `meshkit_report` (INTERFACE) | `report/` | `Result<T>`, `Error`, `Issue`, `Metric`, `AnalysisResult`, `Report` ve JSON yazıcı (`json_writer.hpp`). Mesh'i bilmez. |
| core | `meshkit_core` (STATIC) | `core/` | `Vec3`, `TriangleMesh`, `IMeshImporter` ile STL ve OBJ importer, `buildTopology`, analizler |
| cli | `meshkit_cli` (STATIC) + `meshcheck` | `cli/` | Argüman ayrıştırma ve `run()` (`meshkit_cli`), dört satırlık `main.cpp` (`meshcheck`) |
| bench | `meshbench` | `tools/` | Süre ve bellek ölçümü. Yalnızca `core`'a bağlı, ürünün parçası değil. |
| viewer (isteğe bağlı) | `meshkit_viewer`, `meshkit_wasm` | `viewer/` | Sahne, seçim, welding ve kesit için C++ katmanı, WASM bağlayıcıları, web sayfası. `MESHKIT_BUILD_VIEWER=ON` ile derlenir; core'a çizim bağımlılığı girmez. |
| tests | `meshkit_tests` | `tests/` | GoogleTest |

Bağımlılık tek yönlü: `meshcheck` → `meshkit_cli` → `core` → `report`. `report` hiçbir şeye bağlı değil (sadece `tl::expected`).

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

Bir kenarın sağlığı `topology.edgeKind(e)` ile sorulur ve dört cevaptan birini verir: `Interior` (2 yüz, zıt yönlü: sağlıklı), `Boundary` (1 yüz), `NonManifold` (3+ yüz), `InconsistentWinding` (2 yüz ama aynı yönde). `statistics` ve `validation` aynı tanımı paylaşır.

### Sonuç tipleri (`report/`)

- `Metric`: `{name, value, unit}`. Örnek: `surface_area = 6 model_units^2`.
- `Issue`: `{code, severity, message, location}`. `code` makine okur (`"volume_unreliable"`), `message` insan okur.
- `AnalysisResult`: bir analizin metric'leri, issue'ları, durumu (`Passed`, `Warnings`, ...) ve süresi.
- `Report`: bir dosya için birden çok sonucu toplar: `schemaVersion`, `generator` (örn. `meshcheck 0.1.0`, boşsa JSON'a yazılmaz), `subject`, `unitNote`, `results[]`. JSON'a çevrilen şey budur.

### JSON şeması (`report/.../json_writer.hpp`)

`toJson(report)` ve `writeJson(stream, report)`; seçenek `pretty` (varsayılan açık, kapalıyken tek satır). Başlık yalnızca standart kütüphaneyi kullanır, bu yüzden solver da aynı yazıcıyı bağlayabilir.

| Alan | Tür | Not |
|---|---|---|
| `schemaVersion` | sayı | şu an 1; alan adı ya da anlamı değişirse artar |
| `generator` | metin | isteğe bağlı |
| `subject`, `unitNote` | metin | dosya yolu, birim notu |
| `results[].analysisName` | metin | `statistics`, `validation` |
| `results[].status` | metin | `not_run`, `passed`, `warnings`, `failed`, `cancelled` |
| `results[].elapsedSeconds` | sayı | |
| `results[].metrics[]` | `{name, value, unit}` | `value` sayı; NaN/sonsuz ise `null` |
| `results[].issues[]` | `{code, severity, message, location}` | `severity`: `info`, `warning`, `error` |
| `issues[].location` | `{kind, indices[]}` | `kind`: `none`, `vertex`, `edge`, `face` |

İki ayrıntı önemli. Sayılar `std::to_chars` ile en kısa gidiş-dönüş biçiminde yazılır, yani JSON'u okuyunca tam olarak aynı `double` geri gelir (testle doğrulanıyor). Metinler kaçışlanır; geçersiz UTF-8 baytları (örneğin Windows'ta CP1254 dosya yolundan gelen tek bayt) `U+FFFD` olur, böylece çıktı her zaman geçerli JSON kalır. Enum'lar küçük harfli metin olarak yazılır ve C++ enum'unun sırasına bağlı değildir.

## 4. Nasıl çalışıyor: birim küp örneği

Aynı küp üzerinden hangi adımda ne olduğunu izleyelim.

### 4.1 İçe aktarma (`core/src/stl_importer.cpp`)

Binary STL şu düzende: 80 bayt başlık, 4 bayt üçgen sayısı `n`, sonra her üçgen için 50 bayt (12 normal, 36 vertex, 2 attribute).

**Format tespiti:** dosya boyutu `84 + 50 × n` ise binary'dir. Başlığa bakılmaz, çünkü bazı CAD programları binary dosyanın başlığını `solid` ile yazar ve ASCII'ye benzetir. Boyut tutmazsa ve metin `solid` ile başlıyorsa ASCII sayılır, hiçbiri değilse `MalformedFile` döner.

Küp için: 12 üçgen × 3 = **36 ham vertex**, 12 yüz. Dosyadaki normaller okunmaz, gerekirse vertex'lerden hesaplanır.

### 4.1b OBJ importer (`core/src/obj_importer.cpp`) ve `IMeshImporter`

Aynı küp OBJ'de şöyle yazılır: 8 `v` satırı ve 6 dörtgen `f a b c d`. İki fark önemli:

- **Vertex'ler zaten paylaşımlı.** Küp 36 değil 8 ham vertex ile gelir ve yüzler bu listeye indeksle bakar. Topoloji yine de çalışır (aynı konumdaki ayrı vertex'ler varsa birleştirir), yani iki biçim aynı sonuca varır. `ObjLoad.ObjCubeAndStlCubeAgreeAfterTopology` testi 8 birleşik vertex, 18 kenar, alan 6 ve hacim 1'i iki biçim için karşılaştırır.
- **Çokgenler üçgenlenir.** Dörtgen `(a, b, c, d)` fan ile `(a, b, c)` ve `(a, c, d)` olur. Dönüş yönü korunur, yoksa hacim negatif çıkardı. Fan yalnızca dışbükey ve düzlemsel çokgende doğrudur; içbükey çokgen yanlış üçgenlenir ve bu bilinen bir sınırdır.

Köşe başvurusu `a`, `a/t`, `a//n` ya da `a/t/n` olabilir ve yalnızca `a` okunur. **Negatif indeks** "şimdiye kadar tanımlanan son vertex'ten geriye" demektir, yüzün yazıldığı andaki vertex sayısına göre çözülür (`-1` en son vertex). **Pozitif indeks** vertex'ten önce yazılmış bir yüzde de geçerlidir, bu yüzden aralık kontrolü dosya sonunda yapılır ve hata, en kötü indeksi içeren satırı söyler. Tek sayaç yeterli: en büyük pozitif indeks ve satırı.

Yok sayılanlar hata değildir: `vt`, `vn`, `vp`, `g`, `o`, `s`, `usemtl`, `mtllib`, `l`, `p` ve tanınmayan her anahtar kelime. Satır sonu `\` ile satır birleştirme, `#` yorumları, CRLF, tab ve BOM desteklenir. Hatalar `OBJ, line N: ...` biçimindedir; yüz yoksa `EmptyMesh`, hiç `v`/`f` satırı yoksa (OBJ olmayan bir dosya) `MalformedFile` döner.

**`IMeshImporter` neden şimdi?** İlk karar belgesinde ve Slice 2'de arayüz bilerek yazılmadı: tek biçimle neye ihtiyaç duyacağı bilinemezdi. OBJ gelince şekli belli oldu. Biçime özgü olan yalnızca baytları ayrıştırmaktır (`parse`); dosyayı okumak ortaktır, o yüzden `load` sanal değildir ve `readFileBytes` ile `parse`'ı çağırır. `loadMesh(yol)` uzantıya bakıp doğru importer'ı seçer. İçerik tahmin edilmez: `.stl` adlı bir dosya STL olmak zorundadır, uzantı tanınmıyorsa `UnsupportedFormat` döner ve desteklenenleri sayar. (Slice 7'ye kadar her dosya adı STL sayılıyordu; bu tek davranış değişikliği.)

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

Kontrol: Euler karakteristiği `V − E + F = 8 − 18 + 12 = 2`. Küre benzeri her kapalı yüzeyde 2 çıkar (simitte 0). Testler bunu kontrol eder.

İki köşesi birleşme sonrası aynı noktaya düşen yüz "çökmüş" (collapsed) sayılır ve kenar tablosuna hiç girmez. `isCollapsed(f)` ile sorulur.

### 4.4 İstatistikler (`core/src/statistics.cpp`)

- **Yüzey alanı:** her üçgenin alanı `½ · |(b−a) × (c−a)|`, hepsi toplanır. Küp: 6.
- **İşaretli hacim:** her üçgen ile bir referans noktası bir tetrahedron oluşturur. Tetrahedronların işaretli hacimleri toplanır: `V = (1/6) · Σ dot(a, cross(b, c))` (köşeler referans noktasına göre). Kapalı ve tutarlı yönlü bir yüzeyde dışa bakan yüzler pozitif, referansın arkasındakiler negatif katkı verir ve toplam gerçek hacmi verir. Küp: 1.
- **Referans noktası bbox merkezidir.** Orijin seçilseydi, orijinden çok uzak bir modelde çok büyük ve birbirini götüren terimler yuvarlama hatası üretirdi.
- **Toplama Neumaier telafilidir:** milyonlarca küçük terimi toplarken hata birikmez.

**Hacim ne zaman raporlanır?** Mesh kapalı (hiç boundary yok), manifold (3+ kullanımlı kenar yok) ve tutarlı yönlü ise. Aksi halde `signed_volume` metric'i eklenmez, yerine `volume_unreliable` uyarısı gelir. Açık bir mesh'te sonuç referans noktasına göre değişirdi, yani sayı anlamsız olurdu. Hacim negatifse yüzler içe bakıyordur: `negative_volume` uyarısı.

### 4.5 Validation (`core/src/validation.cpp`)

Üç geçiş yapar ve her sorunu bir konumla raporlar (çökmüş üçgen ölçütü ve parça hesabı `classify.cpp`'dedir, görüntüleyici de onları kullanır):

1. **Yüzler:** çökmüş ya da sıfır alanlı üçgenleri bulur. Test: `|cross(e1, e2)| ≤ 1e-6 × (en uzun kenar)²`. Oran boyutsuz olduğu için ölçekten bağımsızdır. Welding sonrası iki köşesi çakışan yüz de bu gruba girer.
2. **Kenarlar:** her kenar için `edgeKind` sorulur ve sonuca göre `boundary_edge`, `non_manifold_edge` veya `inconsistent_winding` kaydedilir. Konum: kenarın iki birleşik vertex indeksi.
3. **Bağlı bileşenler:** union-find ile, ortak kenarı olan yüzler birleştirilir. Yalnızca bir köşede değen parçalar ayrı sayılır. Çökmüş yüzler bileşen sayılmaz.

| Issue kodu | Seviye | Konum |
|---|---|---|
| `non_manifold_edge` | Error | Edge {a, b} |
| `inconsistent_winding` | Error | Edge {a, b} |
| `boundary_edge` | Warning | Edge {a, b} |
| `degenerate_triangle` | Warning | Face {f} |
| `multiple_components` | Info | yok |
| `issue_list_truncated` | Info | yok |

**Durum:** Error türünden bir sorun varsa `Failed`, yoksa Warning türünden varsa `Warnings`, yoksa `Passed`. Info sorunlar durumu değiştirmez.

**Sınır:** her sorun türü için en fazla `maxIssuesPerCode` (varsayılan 100) konumlu `Issue` saklanır, kalanı yalnızca sayılır. Toplam sayılar her zaman metric'tedir (`boundary_edge_count` gibi) ve durum bu gerçek sayılardan hesaplanır. Böylece milyonlarca açık kenarı olan mesh sonucu şişirmez. Kesildiyse `issue_list_truncated` bilgi mesajı hangi türden kaç tane gösterildiğini söyler.

**Metric'ler:** `duplicate_vertex_count`, `degenerate_triangle_count`, `boundary_edge_count`, `non_manifold_edge_count`, `inconsistent_winding_edge_count`, `component_count`, `euler_characteristic` ve `is_watertight`. `euler_characteristic` yalnızca kapalı, manifold yüzeyde yorumlanır: `2 − 2 × delik sayısı` (küp 2, simit 0).

**Kararlar:** `duplicate_vertex` bir issue değil sadece metric'tir, çünkü her STL dosyasında bu vertex'ler zaten vardır ve temiz bir küp "sıfır sorun" vermelidir. Bağlı bileşen tanımı ortak *kenar*dır, ortak köşe değil. `is_watertight` (delik yok, manifold) ile `inconsistent_winding` bağımsızdır: ters bir yüzü olan ama deliği olmayan mesh için `is_watertight = 1` çıkar.

### 4.5b Kesit (`core/src/slice.cpp`)

`sliceMesh` eksene dik bir düzlemle mesh'i keser. Köşeleri düzlemin iki tarafında kalan her üçgenin iki kenarı kesilir ve bir doğru parçası çıkar. Kesişim noktaları koordinatla değil kenar indeksiyle eşleştiği için parçaları zincirlerken mesafe toleransı gerekmez. Her nokta tam iki parçaya ait değilse (delik ya da non-manifold kenar) sonuç `MalformedFile` hatasıdır. İsteğe bağlı `SliceTrace*` ara adımları görüntüleyici için kaydeder; sonucu etkilemez.

### 4.6 CLI ve çıkış kodları (`cli/src/cli.cpp`)

```text
meshcheck <file.stl|file.obj> [--json <dosya|->] [--max-issues N]
          [--slice <x|y|z>=<c> --slice-out <dosya> [--slice-unit <h>] [--slice-origin <u,v>]]
          [--help] [--version]
```

`parseArgs` yalnızca argümanları yorumlar, hiçbir dosyaya dokunmaz. Katı çalışır: bilinmeyen seçenek, eksik ya da sayı olmayan değer, iki kez verilen seçenek ve fazladan dosya adı hatadır; `--json --max-issues 5` gibi bir komutta `--max-issues` dosya adı olarak yutulmaz. `--` seçenek ayrıştırmayı bitirir (`--` ile başlayan dosya adları için).

`run` ise yükler, topolojiyi kurar, analizleri çalıştırır, hepsini bir `Report`'ta toplar ve çıktıyı yazar. Girdi ve çıktı akışlarını parametre olarak aldığı için testler süreç başlatmadan çağırır.

- `--json dosya`: JSON dosyaya yazılır, metin raporu yine ekrana basılır.
- `--json -`: JSON stdout'a yazılır ve metin raporu basılmaz. Böylece çıktı doğrudan başka bir araca borulanabilir. Hatalar yine stderr'e gider.
- `--max-issues N`: `ValidationOptions::maxIssuesPerCode` değeridir (sorun türü başına). `0` verilirse yalnızca `issue_list_truncated` bilgisi kalır, toplamlar metric'te aynen durur.

| Çıkış kodu | Anlamı |
|---|---|
| 0 | Bütün analizler `Passed`. `Info` düzeyindeki bulgular (örneğin birden çok bileşen) sayılmaz. |
| 1 | Mesh'te sorun bulundu: en az bir analiz `Warnings` ya da `Failed`. |
| 2 | Araç hatası: argüman hatası, dosya okunamadı ya da bozuk, JSON yazılamadı. |

Ayrım bilinçli: 1, "araç çalıştı ve mesh sorunlu" demektir; 2, "araç işini yapamadı" demektir. Bir betik ikisini karıştırmamalı. Önemli bir sonuç: açık bir mesh'te hacim güvenilir olmadığı için `statistics` de `Warnings` verir, yani bu durumda `statistics` tek başına 1 kodunu tetikler.

### 4.7 Benchmark aracı (`tools/meshbench.cpp`)

```text
meshbench <file.stl> [--runs N] [--row]      # ayrıntılı rapor ya da tek markdown satırı
meshbench --header                            # tablo başlığı
tools/bench.sh <meshbench> <dosyalar...>      # her dosya ayrı süreçte, tablo basar
tools/gen_bench_data.py <klasör>              # sentetik büyük STL dosyaları (numpy)
```

Her çalışma dosyayı bastan yukler: `loadStl` → `buildTopology` → `StatisticsAnalysis` → `ValidationAnalysis`. Dört aşama ayrı ayrı zamanlanır (`steady_clock`) ve N çalışmanın medyanı ile en küçüğü raporlanır. İlk çalışma dosya önbelleğini ısıtır, medyan bunu büyük ölçüde dışarıda bırakır.

İki önlem var. Birincisi, çalışmalar arasında yüz sayısı, birleşik vertex sayısı, kenar sayısı, analiz durumları, alan ve hacim karşılaştırılır; biri değişirse araç hata verir. Yanlış sonucu hızlı hesaplamak kazanç değildir. İkincisi, peak RSS (`getrusage`) bütün sürecin zirvesidir, o yüzden `bench.sh` her dosya için ayrı süreç başlatır. Windows'ta peak RSS `n/a` yazar.

Ölçüm gürültülüdür: paylaşımlı bir bulut makinesinde aynı tablo çalıştırmadan çalıştırmaya yüzde otuza kadar oynadı. Süreler büyüklük mertebesi olarak okunmalı. Aracın kendisi `ctest` içinde bir duman testiyle (`meshbench_smoke`) korunur: küp üzerinde çöküp çökmediğini ve alan/hacmi kontrol eder.

## Web görüntüleyici (`viewer/`)

`meshkit_core` Emscripten ile WebAssembly'ye derlenir, çizim Three.js ile yapılır.

```text
dosya -> app.js -> worker.js -> meshkit.wasm (bindings.cpp) -> typed array'ler -> Three.js
```

- Algoritmalar JS'te yeniden yazılmaz; ekranda görülen, çalışan C++ kodunun sonucudur.
- Konumlar bbox merkezine göre `float` gönderilir, orijinden uzak modellerde hassasiyet kaybolmaz.
- Seçimde raycast yalnızca yüzü bulur, en yakın kenar ve köşeyi C++ seçer (`viewer/src/inspect.cpp`).
- Welding adımları `weldedIndex` ve `representative` tablolarından geri okunur, core'a kanca eklenmez (`viewer/src/weld.cpp`).
- Sorun vurgulama 100 ile sınırlı issue listesinden değil topolojiden yapılır (`viewer/src/problems.cpp`).
- Kesit, `sliceMesh`'e verilen isteğe bağlı `SliceTrace*` ile adım adım oynatılır.
- WASM'da `std::stop_token` için `-fexperimental-library` gerekir; ondalık `std::from_chars` olmadığı için `strtod_l` kullanılır, bu yüzden büyük ASCII dosyalar yavaş okunur.

## 5. Hata yönetimi, iptal ve ilerleme

Beklenen hatalar istisna değil, `Result<T>` olarak döner (şimdilik `tl::expected`, C++23'te `std::expected`).

| `ErrorCode` | Ne zaman |
|---|---|
| `FileNotFound`, `FileReadFailed` | dosya yok / okunamadı |
| `MalformedFile` | bozuk, kesik, NaN/Inf içeren STL; geçersiz indeks |
| `UnsupportedFormat` | 32-bit indekse sığmayacak kadar büyük |
| `EmptyMesh` | sıfır üçgen |
| `Cancelled` | `stop_token` ile iptal edildi |
| `InvalidArgument` | komut satırı argümanı geçersiz (yalnızca CLI kullanır) |
| `Internal` | geçersiz tolerans, topoloji ile mesh uyuşmuyor |

Her analiz `AnalysisContext{mesh, topology, stop, progress}` alır. Uzun döngüler her 65.536 yüzde bir iptali kontrol eder ve ilerlemeyi bildirir. CLI bunları boş bırakır. İleride görüntüleyici analizi `std::jthread` ile çalıştırıp UI'ı dondurmadan ilerleme çubuğu gösterecek.

## 6. İlk karar belgesi ile uygulama arasındaki farklar

İlk mimari karar belgesinde (repo dışında) yazanlarla bugünkü kod arasında bilinçli sapmalar var:

| Başlangıç kararı | Şimdi | Neden |
|---|---|---|
| C++23 + `std::expected` | C++20 + `tl::expected` | Standart kütüphane desteği derleyiciye ve platforma göre değişiyor. Geçiş tek bir alias değişikliği (`result.hpp`). |
| Dahili birim metre (SI) | Birimsiz `model_units` | STL/OBJ'de birim bilgisi yok. Birim bilinmiyorsa "metre" demek yalan olur. Kullanıcı seçimli ölçek çarpanı sonra eklenebilir. |
| Ortak `Geometry` arayüzü ve hiyerarşi | Yalnızca `TriangleMesh` | İkinci tür gelmeden arayüzün neye ihtiyacı olduğu bilinmez. Erken soyutlama kaçınıldı. |
| Importer arayüzü baştan | `IMeshImporter` OBJ gelince (Slice 8) | STL tek başına arayüzün şeklini belirlemezdi. İkinci kullanım gelince ortak olan (dosyayı okumak) ve farklı olan (baytları ayrıştırmak) belli oldu. |
| `meshId` / `meshVersion` | Yok | Mesh yüklendikten sonra değişmiyor (immutable). Düzenleme/onarım gelince eklenecek. |
| Assimp, Eigen | Kullanılmıyor | Özel importer'lar yazıldı (STL, OBJ), matematik küçük bir `Vec3` ile yetiyor. |
| Çıkış kodu: "1 uyarı, 2 hata" | 0 temiz, 1 mesh'te sorun (uyarı ya da hata), 2 araç hatası | Betiğin "mesh sorunlu" ile "araç çalışamadı" durumlarını ayırabilmesi gerekir. Argümansız çağrı da artık 2 (kullanım hatası). |
| Önce pencere (dikey dilim 1) | Önce çekirdek + CLI | Sonradan verilen "core-first" kararı: görüntüleyici en sona kaldı. |
| İptal/ilerleme "ileride" | Baştan arayüzde | Sonradan eklemek tüm analizlerin imzasını değiştirmek demek. |
| Adjacency tabloları | Aynı, ama CSR kenar tablosu | Half-edge'e geçiş gerekirse analizler tabloya doğrudan bağımlı değil. |

Değişmeyenler: modüler katmanlı yapı, GoogleTest, AoS ve değer sahipliği, tahribatsız doğrulama, ölçeğe duyarlı tolerans, mesh'ten ayrı sonuç modeli, küçük commit'lerle dikey dilimler.

## 7. Test stratejisi

191 GoogleTest testi (görüntüleyici açıkken 210) ve bir duman testi, `ctest --test-dir build` ile çalışır:

| Dosya | Ne test eder |
|---|---|
| `test_vec3.cpp`, `test_result.cpp` | temel matematik, hata tipleri |
| `test_stl_importer.cpp` | format tespiti, ASCII/binary eşitliği, bozuk ve kesik dosyalar, NaN, CRLF, büyük/küçük harf |
| `test_obj_importer.cpp` | küp (üçgen, dörtgen, negatif indeks, tam sözdizimi), fan yönü ve altıgen alanı, dört köşe başvuru biçimi, sonradan tanımlanan vertex'e pozitif başvuru, yok sayılan satırlar, boşluk/CRLF/BOM/`\` varyantları, kullanılmayan vertex bbox'ı bozmaz, tekrarlanan indeks, hata mesajları ve satır numaraları, OBJ küpü ile STL küpünün aynı sonuç vermesi |
| `test_importer.cpp` | uzantı eşleştirme (büyük/küçük harf), bilinmeyen uzantı, `load` ile `parse` uyumu, yanlış uzantı |
| `test_topology.cpp` | küp (8 vertex, 18 kenar, Euler), tolerans ve ölçek bağımsızlığı, açık/ters/non-manifold/çökmüş yüz, `edgeKind` |
| `test_statistics.cpp` | küp, tetrahedron ve simit (alan, hacim), ölçek, uzak ofset, açık mesh, iptal, ilerleme |
| `test_validation.cpp` | temiz küp/tetrahedron/simit, açık küp, ters yüz, non-manifold, çökmüş ve sıfır alanlı üçgen, ayrı bileşenler, issue sınırı, iptal, ilerleme, `statistics` ile tutarlılık |
| `test_json_writer.cpp` | birebir beklenen çıktı (kompakt ve girintili), enum adları, sayıların tam gidiş-dönüşü, NaN/sonsuz → `null`, kaçışlar, UTF-8 (geçerli ve geçersiz diziler), gerçek küp raporu |
| `test_slice.cpp` | kesit konturları |
| `test_viewer_*.cpp` | sahne, seçim, welding, sorun vurgulama ve kesit katmanı (yalnızca görüntüleyici açıkken) |
| `test_cli.cpp` | argüman ayrıştırma (geçerli ve hatalı her durum), çıkış kodları, `--json -` ve `--json dosya`, yazılamayan yol, `--max-issues`, OBJ (çıkış kodları, STL ile aynı sayılar, `.OBJ`, bozuk OBJ'de satır numarası, desteklenmeyen uzantı) |

Testler GCC 13 ve Clang 18 ile derlenip çalıştırıldı. `.github/workflows/ci.yml` aynı adımları (Release derleme, `ctest`) her push ve pull request'te iki derleyiciyle koşturur.

`tests/json_check.hpp` testler için yazılmış küçük ve katı bir JSON okuyucudur. Yazıcının çıktısını string karşılaştırmasıyla değil, bağımsız bir okuyucuyla doğrulamak için var; okuyucunun kendisi de kötü girdileri reddettiği testle doğrulanır. Üretim kodunda kullanılmaz.

Beklenen değerler bağımsız bilinen geometriden gelir (küp: alan 6, hacim 1; tetrahedron: hacim 1/6), kodun kendi çıktısından değil.

`tools/gen_bench_data.py` büyük (yaklaşık 1M üçgen) sentetik dosyalar üretir; bunlar repoya girmez (`data/bench/` `.gitignore`'da).

`data/` altındaki küçük STL ve OBJ dosyalarını `tools/gen_test_data.py` üretir. OBJ tarafı: `cube_quads.obj` (6 dörtgen), `cube_negative.obj` (yalnızca negatif indeks), `cube_full_syntax.obj` (yorum, `mtllib`, `usemtl`, `g`, `s`, `vt`, `vn`, `v/vt/vn` ve `v//vn` yüzler) ve `open_cube.obj` (üst yüz yok). Dördü de aynı birim küptür. `bad_header_solid.stl` binary olup başlığı `solid` ile başlayan dosyadır (format tespiti tuzağı). `open_cube.stl`, `flipped_face.stl`, `degenerate.stl` ve `non_manifold.stl` validation testleri için bilerek bozulmuş meshlerdir.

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
| Bağlı bileşen | Ortak kenarlar üzerinden birbirine bağlanabilen yüzlerin oluşturduğu ayrı parça. |
| Genus (delik sayısı) | Yüzeydeki "kulp" sayısı: küre 0, simit 1. Kapalı yüzeyde `V − E + F = 2 − 2·genus`. |
| Union-find | Elemanları gruplara ayıran ve grupları hızlıca birleştiren veri yapısı. Bağlı bileşenleri bulmak için kullanılır. |
