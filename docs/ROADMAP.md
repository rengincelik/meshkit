# Yol haritası ve durum

Bu belge "neredeyiz, sırada ne var" sorusunun cevabıdır. Projenin nasıl çalıştığı için [ARCHITECTURE.md](ARCHITECTURE.md) dosyasına bak.

Her dilim (slice) bittiğinde önce `ctest` yeşil olmalı, sonra commit atılır ve aşağıdaki tablo güncellenir.

## Durum özeti

| # | Dilim | Durum | Ne kazandırdı |
|---|---|---|---|
| 1 | İskelet | ✅ bitti | CMake, `Vec3`, `Result`, `Issue`/`Metric`/`AnalysisResult` tipleri |
| 2 | STL importer | ✅ bitti | ASCII + binary okuma, boyutla format tespiti, bozuk dosya hataları |
| 3 | Topoloji | ✅ bitti | Welding (hash grid), kenar tablosu, çökmüş yüz tespiti |
| 4 | Statistics | ✅ bitti | Sayılar, bbox, yüzey alanı, güvenilirlik kontrollü işaretli hacim |
| 5 | Validation | ⏳ sırada | Konumlu sorun listesi (açık kenar, non-manifold, ters yüz, ...) |
| 6 | JSON + CLI | ☐ | `--json`, `--max-issues`, çıkış kodları |
| 7 | Benchmark | ☐ | Gerçek dosyalarla ölçüm, README tablosu |
| 8 | OBJ importer | ☐ | `v` / `f` okuma, çokgenleri üçgenleme |

Şu anki toplam: 70 test, hepsi yeşil. Elimizde `meshcheck dosya.stl` ile yükleyen, topoloji çıkaran ve istatistik basan çalışan bir araç var.

## Sıradaki dilimler

### Slice 5: Validation

Amaç: "bu mesh'te ne yanlış ve nerede?" sorusuna cevap vermek.

| Issue kodu | Anlamı | Seviye |
|---|---|---|
| `duplicate_vertex` | welding'de birleşen vertex'ler (STL'de beklenen) | Info |
| `degenerate_triangle` | alanı kenar uzunluklarına göre ihmal edilebilir üçgen | Warning |
| `boundary_edge` | tek yüzü olan kenar (delik) | Warning |
| `non_manifold_edge` | 3+ yüzü olan kenar | Error |
| `inconsistent_winding` | komşu yüzler kenarı aynı yönde kullanıyor | Error |
| `multiple_components` | birden çok bağlı parça | Info |

Ek metric'ler: `boundary_edge_count`, `non_manifold_edge_count`, `component_count`, `is_watertight`.

Yapılacaklar:
- Her issue bir konum taşır (kenar/yüz indeksi). Görüntüleyici ileride bunları kırmızı çizecek.
- Milyonlarca issue çıkabilir: ilk N tanesi `Issue` olarak saklanır, toplam sayı metric'te kalır.
- Bağlı bileşenler kenar tablosundan union-find ile bulunur.
- `statistics.cpp` içindeki kenar sınıflandırması buraya taşınıp iki analiz tarafından paylaşılır.
- Yeni test dosyaları: `open_cube.stl`, `flipped_face.stl`, `degenerate.stl`, `non_manifold.stl`.

Bitti sayılır: bozuk test mesh'lerinin her biri beklenen issue koduyla ve doğru sayıyla raporlanıyor, temiz küp sıfır issue veriyor.

### Slice 6: JSON ve CLI

- `JsonWriter` (`Report` → JSON). Şema: `schemaVersion`, `subject`, `unitNote`, `results[]`.
- `meshcheck dosya.stl --json out.json --max-issues N`.
- Çıkış kodu: 0 temiz, 1 uyarı var, 2 hata (dosya okunamadı vb.).
- README'ye gerçek bir örnek çıktı.

### Slice 7: Benchmark

- 1M üçgenlik gerçek bir STL ile yükleme, topoloji ve analiz süreleri. Şimdiki sayılar sentetik ızgara ve torus meshlerinden.
- README'deki tabloyu gerçek ölçümle güncelle.

### Slice 8: OBJ importer

- Yalnızca `v` ve `f`. Çokgenler fan ile üçgenlenir, negatif indeksler desteklenir.
- İkinci importer geldiği için bu noktada ortak `IMeshImporter` arayüzü çıkarılır (ikinci örnek olmadan yazılmadı).

## Aşamalar

### MVP: çekirdek + CLI (Slice 1-8)

Bitti sayılır: `meshcheck model.stl` anlamlı bir rapor veriyor, `--json` ile makine okur çıktı üretiyor, STL ve OBJ okunuyor, testler yeşil, README güncel. MVP tek başına portfolyoya girebilecek kalitede olmalı.

### v1: görsel katman

- GLFW + OpenGL 3.3 Core + Dear ImGui görüntüleyici (solid/wireframe, kamera).
- Sorunları 3B'de vurgulama: boundary edge'leri kırmızı çiz, listeden tıklayınca kameraya odakla.
- Kesit düzlemi ve 2B poliline çıktısı (v2 köprüsünün ilk yarısı).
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

- **CI:** GitHub Actions ile derleme + `ctest` eklemek (Slice 6'dan sonra iyi bir zaman). README'ye rozet portfolyoda iyi görünür.
- **Lisans:** henüz seçilmedi.
- **C++23:** `std::expected` desteği GCC 12+, Clang 16+, MSVC 19.33+ ile oturdu, geçiş ne zaman yapılacak? (`result.hpp` içindeki tek alias değişir.)
- **Gerçek test dosyaları:** benchmark ve validation için birkaç gerçek STL (farklı kaynaklardan, bozuk olanlar dahil) toplanacak.
