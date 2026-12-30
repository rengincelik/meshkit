# Yol haritası ve durum

Bu belge "neredeyiz, sırada ne var" sorusunun cevabıdır. Projenin nasıl çalıştığı için [ARCHITECTURE.md](ARCHITECTURE.md), kodu satır satır çalışmak için [CODE_TOUR.md](CODE_TOUR.md) dosyasına bak.

Her dilim (slice) bittiğinde önce `ctest` yeşil olmalı, sonra commit atılır ve aşağıdaki tablo güncellenir.

## Durum özeti

| # | Dilim | Durum | Ne kazandırdı |
|---|---|---|---|
| 1 | İskelet | ✅ bitti | CMake, `Vec3`, `Result`, `Issue`/`Metric`/`AnalysisResult` tipleri |
| 2 | STL importer | ✅ bitti | ASCII + binary okuma, boyutla format tespiti, bozuk dosya hataları |
| 3 | Topoloji | ✅ bitti | Welding (hash grid), kenar tablosu, çökmüş yüz tespiti |
| 4 | Statistics | ✅ bitti | Sayılar, bbox, yüzey alanı, güvenilirlik kontrollü işaretli hacim |
| 5 | Validation | ✅ bitti | Konumlu sorun listesi: açık kenar, non-manifold, ters yüz, çökmüş üçgen, bağlı parçalar |
| 6 | JSON + CLI | ✅ bitti | `--json`, `--max-issues`, çıkış kodları, `meshkit_cli` kütüphanesi |
| 7 | Benchmark | ✅ bitti (gerçek dosya hariç) | `meshbench` aracı, sentetik 1M üçgenlik ölçümler, README tablosu |
| 8 | OBJ importer | ✅ bitti | `v` / `f` okuma, çokgenleri üçgenleme, `IMeshImporter`, `loadMesh`, CI |

Şu anki toplam: 181 GoogleTest testi ve `meshbench` için bir duman testi, hepsi yeşil. Elimizde `meshcheck dosya.stl` ile yükleyen, topoloji çıkaran, istatistik basan, mesh'i doğrulayan ve sonucu JSON ile çıkış koduna döken çalışan bir araç var.

## Sıradaki dilimler

### Slice 5: Validation (bitti)

Yapılanlar: `ValidationAnalysis` boundary edge, non-manifold edge, ters yönlü yüz, çökmüş/sıfır alanlı üçgen ve bağlı bileşenleri konumlarıyla raporluyor. Detay: [ARCHITECTURE.md](ARCHITECTURE.md) §4.5.

İlk plandan sapmalar:
- `duplicate_vertex` issue değil metric oldu (`duplicate_vertex_count`). Her STL'de bu vertex'ler var, temiz bir küp sıfır issue vermeli.
- Kenar sınıflandırması `MeshTopology::edgeKind` olarak topolojiye taşındı ve `statistics` ile `validation` aynı tanımı paylaşıyor.
- Her sorun türü için sınır eklendi (`maxIssuesPerCode`, varsayılan 100), toplam sayılar metric'te.
- Eklenen metric'ler: `euler_characteristic`, `is_watertight`.

### Slice 6: JSON ve CLI (bitti)

Yapılanlar: `report/.../json_writer.hpp` (`Report` → JSON), `meshcheck dosya.stl --json <dosya|-> --max-issues N`, çıkış kodları, README'de gerçek örnek. Detay: [ARCHITECTURE.md](ARCHITECTURE.md) §3 (şema) ve §4.6 (CLI).

İlk plandan sapmalar:
- Çıkış kodu 1 artık yalnızca "uyarı" değil, "mesh'te sorun var" (`Warnings` ya da `Failed`). 2 yalnızca araç hatası. Argümansız çağrı 1 yerine 2 verir.
- `--json -` JSON'u stdout'a yazar ve metin raporunu kapatır (borulama için).
- CLI `main.cpp`'den çıkıp `meshkit_cli` kütüphanesine taşındı, testler süreç başlatmadan `run()` çağırıyor.
- `Report`'a `generator` alanı eklendi. Yeni `ErrorCode::InvalidArgument`.
- JSON enum'ları küçük harfli metin (`warnings`, `edge`), sayılar tam gidiş-dönüş biçiminde, NaN/sonsuz `null`.
- Dosya yolu geçersiz UTF-8 içerirse JSON'a `U+FFFD` yazılır, çıktı geçerli kalır.

### Slice 7: Benchmark (bitti, gerçek dosyalar hariç)

Yapılanlar: `tools/meshbench.cpp` (yükleme, topoloji, istatistik ve doğrulama süreleri ayrı ayrı, N çalışmanın medyanı ve en küçüğü, peak RSS, çalışmalar arası sonuç tutarlılığı kontrolü), `tools/bench.sh` (her dosya ayrı süreçte, markdown tablo), `tools/gen_bench_data.py` (numpy ile 1M üçgenlik simit: kapalı, karıştırılmış sıra, hasarlı, ASCII). README'deki tablo bu araçla üretildi. Detay: [ARCHITECTURE.md](ARCHITECTURE.md) §4.7.

Bulgular:
- 1M üçgen bu makinede yaklaşık 0,9–1,5 s. Süre ağırlıkla topolojide (yaklaşık %85).
- Yüz sırası karıştırılınca topoloji yaklaşık 2 kat yavaşlıyor (bellek yerelliği).
- ASCII okuma binary'den bayt başına yaklaşık 6 kat, üçgen başına yaklaşık 25 kat yavaş (yaklaşık 160 MiB/s, binary yaklaşık 900 MiB/s).
- Slice 4 ile şimdiki kod aynı dosyada aynı sürede çalışıyor, yani Slice 5 ve 6 performansı bozmadı.

Sapmalar ve eksikler:
- **Gerçek STL yok.** Bu ortamdan dış sitelere erişim olmadığı için bütün sayılar sentetik. README bunu açıkça yazıyor. Kendi makinende birkaç gerçek dosyayla `meshbench` çalıştırıp tabloya eklemek açık iş.
- Önceki README'deki "~0,52 s topoloji" sayısı bu makinede tekrar edilemedi. Aynı koddan farklı oturumlarda 0,7–1,0 s ölçüldü, o sayı daha hızlı bir oturumdan gelmişti. Tablo yeni ölçümle değiştirildi ve ±%30 oynadığı yazıldı.
- Topoloji içinde welding ile kenar tablosunun payı ayrıca profillenmedi. Hızlandırma gerekirse ilk iş profil çıkarmak.

### Slice 8: OBJ importer (bitti)

Yapılanlar: `parseObj`/`loadObj` (`v` ve `f`; `a`, `a/t`, `a//n`, `a/t/n`; negatif indeks; fan üçgenleme), `IMeshImporter` + `StlImporter` + `ObjImporter`, uzantıya göre `loadMesh`, CLI ve `meshbench` OBJ okuyor, GitHub Actions workflow'u. Detay: [ARCHITECTURE.md](ARCHITECTURE.md) §4.1b.

Kararlar ve sapmalar:
- `IMeshImporter` OBJ gelince çıkarıldı, planlandığı gibi. Şekli: `name`, `extensions`, sanal `parse`, sanal olmayan `load` (dosya okumak ortak).
- **Davranış değişikliği:** uzantı tanınmıyorsa (`model.bin`, uzantısız) artık hata veriliyor. Eskiden her dosya adı STL sayılırdı. İçerik tahmini yapılmıyor. İstenirse `--format stl|obj` bayrağı eklenebilir, şimdilik eklenmedi.
- Pozitif indeks vertex'ten önce yazılabilir (dosya sonunda kontrol), negatif indeks yüzün yazıldığı andaki sayıya göre çözülür.
- `vt`, `vn`, grup, malzeme, çizgi ve nokta yok sayılıyor (hata değil).
- Fan üçgenleme içbükey çokgende yanlış. Gerçek exporter dosyalarında nadir, ama bilinen bir sınır. Düzeltmek (ear clipping) ayrı bir iş.
- Slice 6'dan kalma bir test yardımcısı (`tests/json_check.hpp`) clang'da derlenmiyordu; CI için clang'ı denerken yakalandı ve düzeltildi.
- Ortak dosya okuma ve sayı ayrıştırma `core/src/io_util` içine taşındı (davranış değişmeden, ayrı commit).

Eksik: gerçek dünyadan OBJ dosyalarıyla deneme yok. Testler elle yazılmış ve üretilmiş dosyalara dayanıyor. Birkaç gerçek OBJ (Blender, CAD exporter'ları, `v` satırında renk olanlar) ile `meshcheck` çalıştırmak açık iş.

### Slice 9: Kesit alma (bitti)

`sliceMesh` (`core/src/slice.cpp`) mesh'i eksene dik düzlemle kesip kapalı konturlar üretir; `meshcheck --slice z=0.5 --slice-out dosya.txt` bunları solver'ın `step_k --obstacles` biçiminde yazar. Parçalar koordinatla değil welded kenar indeksiyle zincirlenir. Düzlemdeki vertex "üstte" sayılır. v1'deki "kesit düzlemi" maddesinin çekirdek kısmı budur; görüntüleyici gösterimi hâlâ v1'de.

## Aşamalar

### MVP: çekirdek + CLI (Slice 1-8)

Bitti sayılır: `meshcheck model.stl` anlamlı bir rapor veriyor, `--json` ile makine okur çıktı üretiyor, STL ve OBJ okunuyor, testler yeşil, README güncel. MVP tek başına portfolyoya girebilecek kalitede olmalı.

**Durum: MVP'nin kodu tamam** (Slice 1-8). Kalan iki şey kod değil, doğrulama: gerçek STL ve OBJ dosyalarıyla ölçüm ve deneme, ve CI'nin GitHub'da ilk kez yeşil çalışması.

### v1: görsel katman

- ✅ Web görüntüleyici (WebAssembly + Three.js): solid/wireframe, seçim, welding, sorun vurgulama, kesit. Ayrıntı: [VIEWER.md](VIEWER.md). İlk plandaki GLFW + OpenGL + Dear ImGui yerine geçti.
- ✅ Kesit düzlemi ve 2B poliline çıktısı (v2 köprüsünün ilk yarısı).
- Mesh kalite metrikleri: aspect ratio, skewness, minimum açı.
- Analizleri `std::jthread` üzerinde çalıştırıp ilerleme/iptal arayüzüne bağlamak.

v1 bitince burada dur ve yayınla. v2'yi v1 bitmeden başlatma.

### v2: CFD solver ve PipeFlow ile entegrasyon

Hedef: "mesh'ten çözüme" hikayesini dürüst ve küçük kapsamda kurmak.

1. Kesit poliline → solver'daki engel maskesi (Grid üzerinde point-in-polygon, mevcut IBM altyapısına girdi olarak).
2. Solver'a headless CLI modu ve JSON çıktısı (ΔP, debi, residual, hata normları). Solver yalnızca `meshkit_report`'u bağlar.
3. 2B ani genleşme vakasını çözüp ΔP'den K kayıp katsayısını çıkarmak, PipeFlow'daki Borda-Carnot sonucuyla karşılaştırmak (aynı zamanda doğrulama).
4. PipeFlow'a "K override" alanı ve K-tablosu JSON import'u (mevcut export/import şeması genişletilir).

Dürüst sınır: 2B solver gerçek 3B dirsek K'sını vermez, düzlemsel genleşme ve orifis gibi vakalar uygundur. "3B CAD'den otomatik CFD" gibi bir iddia kurulmayacak.

### Sonrası (şimdilik park)

Kullanıcı onaylı mesh onarımı, self-intersection tespiti, hacim mesh'leri (tetrahedral), 3B solver, half-edge veri yapısı, ortak `Geometry` arayüzü (ikinci geometri türü gerçekten gelince), `meshId`/`meshVersion` (düzenleme özelliği gelince).

## Riskler ve kurallar

- **En büyük risk kapsamdır, teknik değil.** Yarım kalmış büyük bir uygulama, bitmiş küçük bir uygulamadan zayıf görünür. Sıra: MVP → v1 → v2.
- Rendering basit kalacak. Değer analiz kalitesinde.
- Her dilimde önce test, sonra özellik. Beklenen değer bilinen geometriden gelir.
- Spekülatif soyutlama yok: arayüz, ikinci kullanım gelince çıkarılır.

## Açık sorular

- **CI:** workflow yazıldı (g++ ve clang++, ubuntu-24.04) ve aynı adımlar yerelde iki derleyiciyle denendi, ama GitHub'da henüz çalışmadı. İlk push'tan sonra Actions sekmesine bak. README'deki rozet o zamana kadar "no status" gösterir.
- **Lisans:** henüz seçilmedi.
- **C++23:** `std::expected` desteği GCC 12+, Clang 16+, MSVC 19.33+ ile oturdu, geçiş ne zaman yapılacak? (`result.hpp` içindeki tek alias değişir.)
- **Gerçek test dosyaları:** benchmark ve validation için birkaç gerçek STL (farklı kaynaklardan, bozuk olanlar dahil) toplanacak.
