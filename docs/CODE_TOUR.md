# Kod turu: kodu satır satır nasıl çalışırsın

Bu belge kodu baştan sona, doğru sırayla okumak içindir. Büyük resim için önce [ARCHITECTURE.md](ARCHITECTURE.md) dosyasının §1 ve §4 bölümlerine bak, sonra buraya dön.

Her dosya için dört şey var: **amaç**, **okurken bak**, **kendine sor** (cevaplar açılır kutuların içinde, önce kendin düşün) ve **dene** (kodu bozup ne olduğunu gör). Bir yeri anlamak için en iyi test, onu kendi cümlenle başkasına anlatabilmektir. Anlatamıyorsan o satıra geri dön.

Toplam süre yaklaşık 8-10 saat. Önerilen bölünme: 5 oturum.

## 0. Önce çalıştır (15 dk)

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build -j
ctest --test-dir build                        # hepsi yeşil olmalı
./build/meshcheck data/cube_binary.stl        # temiz küp
./build/meshcheck data/open_cube.stl          # üst yüzü yok
./build/meshcheck data/flipped_face.stl       # bir yüzü ters
./build/meshcheck data/non_manifold.stl       # üç üçgen aynı kenarda
```

Tek bir test grubunu çalıştırmak için: `./build/tests/meshkit_tests --gtest_filter=Topology.*`

Dört çıktıyı yan yana oku. Hangi sayı neden değişti? Cevabı bulamazsan bu turun geri kalanı onu açıklayacak.

## Okuma sırası

| # | Dosya | Süre | Ne öğrenirsin |
|---|---|---|---|
| 1 | `core/include/meshkit/math/vec3.hpp` | 15 dk | `dot`, `cross`, `norm` |
| 2 | `report/include/meshkit/report/*.hpp` | 20 dk | `Result<T>`, `Issue`, `Metric` |
| 3 | `core/include/meshkit/mesh/triangle_mesh.hpp` | 5 dk | ham veri |
| 4 | `core/src/stl_importer.cpp` | 60 dk | dosya formatı, hata yönetimi |
| 5 | `core/include/meshkit/mesh/topology.hpp` + `core/src/topology.cpp` | 2-3 saat | welding, kenar tablosu (projenin kalbi) |
| 6 | `core/include/meshkit/analysis/analysis.hpp` + `core/src/statistics.cpp` | 45 dk | analiz arayüzü, alan ve hacim |
| 7 | `core/src/validation.cpp` | 60 dk | sorun bulma, union-find |
| 8 | `report/include/meshkit/report/json_writer.hpp` | 45 dk | sayı ve metin nasıl JSON olur |
| 9 | `cli/src/cli.cpp` + `cli/main.cpp` | 45 dk | argümanlar, çıkış kodları, her şeyin birleştiği yer |
| 10 | `tests/*.cpp` | okurken | beklenen değerler nereden geliyor |
| 11 | `tools/meshbench.cpp` | 30 dk | isteğe bağlı: süre ölçümü |
| 12 | `core/src/obj_importer.cpp` + `core/include/meshkit/io/importer.hpp` | 60 dk | ikinci biçim, arayüzün şekli |

Testleri her dosyadan sonra yanında oku: örneğin topolojiyi okuduktan sonra `tests/test_topology.cpp`.

## 1. `vec3.hpp`

**Amaç:** 3 boyutlu vektör ve temel işlemler.

**Okurken bak:** `template <class T>` ile `Vec3d`/`Vec3f` takma adları, `operator==(...) = default`, serbest fonksiyonlar `dot`, `cross`, `norm`.

**Kendine sor**

<details><summary>Neden şablon (template) ve neden `Vec3d` takma adı var?</summary>
Aynı kod hem `double` (analiz) hem `float` (ileride render) için çalışsın. Analiz tarafı hep `Vec3d` kullanır.
</details>

<details><summary><code>bool operator==(const Vec3&) const = default;</code> ne yapar?</summary>
Üyeleri sırayla karşılaştıran eşitliği derleyici üretir (C++20). Testlerdeki <code>EXPECT_EQ(a, b)</code> buna dayanır. Not: <code>double</code>'larda birebir eşitliktir, yaklaşık karşılaştırma değil.
</details>

**Dene:** `cross(a, b)` ile `cross(b, a)`'yı kağıtta hesapla, sonra `tests/test_vec3.cpp` içindeki `CrossIsAntiCommutative` testini oku.

## 2. `result.hpp` ve `analysis_result.hpp`

**Amaç:** Hataların ve sonuçların tipleri. Mesh'ten bağımsızdır.

**Okurken bak:** `Result<T>`, `Error`, `ErrorCode`, `fail()`; `Issue`, `Metric`, `AnalysisResult`.

**Kendine sor**

<details><summary>Neden istisna (exception) yok da <code>Result&lt;T&gt;</code> var?</summary>
Bozuk dosya beklenen bir durumdur, program hatası değil. Hata fonksiyonun imzasında görünür, çağıran onu kontrol etmek zorunda kalır, normal akışta istisna maliyeti de yoktur.
</details>

<details><summary><code>return fail(...)</code> neden <code>Result&lt;TriangleMesh&gt;</code> döndüren fonksiyonda derleniyor?</summary>
<code>fail</code> bir <code>tl::unexpected&lt;Error&gt;</code> döndürür. <code>tl::expected</code> bundan örtük (implicit) olarak oluşturulabilir.
</details>

<details><summary><code>Issue::code</code> neden enum değil string?</summary>
JSON'da kararlı kalır. Başka projeler (örneğin CFD solver) kendi kodlarını bu enum'u değiştirmeden ekleyebilir.
</details>

**Dene:** Olmayan bir dosya ver: `./build/meshcheck yok.stl; echo $?` Mesajı ve çıkış kodunu (2) gör.

## 3. `triangle_mesh.hpp`

**Amaç:** Importer'ın verdiği ham hal. Hiçbir şey birleştirilmez veya düzeltilmez.

**Kendine sor**

<details><summary>STL'den gelen mesh'te <code>faces[i]</code> hangi indeksleri tutar?</summary>
<code>{3i, 3i+1, 3i+2}</code>: her üçgen kendi üç vertex'ini taşır, paylaşım yoktur. Küp bu yüzden 8 değil 36 vertex ile gelir.
</details>

<details><summary>İndeksler neden <code>uint32_t</code>?</summary>
4 bayt: bellek tasarrufu ve ileride GPU index buffer'ıyla uyum. Sınır yaklaşık 1.4 milyar üçgendir, kodda bu aşılırsa hata döner.
</details>

## 4. `stl_importer.cpp`

**Amaç:** Dosyadaki baytları `TriangleMesh`'e çevirmek, bozuk girdide çökmemek.

**Okurken bak:** `detectStlFormat` → `parseBinary` / `parseAscii` → `loadStl`. ASCII tarafında `Tokenizer` sınıfı ve `bad` lambda'sı (hata mesajında facet numarası).

**Kendine sor**

<details><summary>Format tespiti neden başlığa değil dosya boyutuna bakıyor?</summary>
Bazı CAD programları binary dosyanın başlığını <code>solid</code> ile yazar. <code>boyut == 84 + 50 × n</code> eşitliği çok daha güvenilirdir. <code>bad_header_solid.stl</code> bu tuzağın örneği.
</details>

<details><summary><code>readU32</code> neden <code>memcpy</code> kullanıyor, <code>*(uint32_t*)p</code> değil?</summary>
Hizalama ve strict-aliasing yüzünden tanımsız davranış olabilir. <code>memcpy</code> güvenlidir ve derleyici onu aynı hızda optimize eder.
</details>

<details><summary>ASCII'de <code>skipLine()</code> ne işe yarıyor?</summary>
<code>solid</code> satırının geri kalanını (adı) atlar. Ad boşluk içerebildiği için token olarak okunamaz.
</details>

<details><summary><code>parseDouble</code> baştaki <code>+</code>'yı neden kendisi siliyor?</summary>
<code>std::from_chars</code> <code>+1.0</code> değerini kabul etmez, bazı dosyalar <code>+1.0e+00</code> yazar.
</details>

**Dene**
- Binary dosyanın son 10 baytını kes ve çalıştır: `head -c 674 data/cube_binary.stl > cut.stl; ./build/meshcheck cut.stl`. Mesaj ne diyor, neden?
- ASCII dosyadan bir `vertex` satırını sil: `sed 5d data/cube_ascii.stl > bad.stl; ./build/meshcheck bad.stl`. Mesaj hangi facet'i gösteriyor?

## 5. `topology.hpp` ve `topology.cpp` (projenin kalbi)

**Amaç:** 36 ham vertex'i 8 gerçek köşeye indirmek ve hangi yüzlerin hangi kenarı paylaştığını bulmak. Önce `ARCHITECTURE.md` §4.2 ve §4.3'ü oku.

**Okurken bak:** Dosyayı üç parça olarak oku:
1. Doğrulama ve tolerans: indeks kontrolü, bbox, `tol`, `cell`.
2. Welding döngüsü: `CellKey a`/`b` (aranacak hücre aralığı), `next` zinciri, `best` (en yakın aday).
3. Kenar tablosu: `EdgeSlot`, `std::sort`, `edgeUses`/`edgeUseOffsets`, `forward`.

**Kendine sor**

<details><summary>Hücre boyutu neden toleransın 16 katı?</summary>
Bir vertex'in tolerans yarıçapı çoğu zaman tek hücreye sığsın diye. Hücre toleransa eşit olsaydı her vertex için yaklaşık 8 hücreye bakmak gerekirdi, 16 katında ortalama 1-2 hücre yeter. Hücre çok büyük olsaydı da bir hücrede çok vertex birikir ve zincir uzardı.
</details>

<details><summary>Welding neden "en yakın adayı" seçiyor?</summary>
Tolerans içinde birden fazla aday olabilir. En yakını seçmek sonucu belirli ve mantıklı yapar. <code>Topology.WeldsToNearestCandidate</code> testi bunu 0, 1.0, 0.45, 0.55 noktalarıyla gösterir.
</details>

<details><summary><code>representative[w]</code> ne işe yarıyor?</summary>
Birleşik vertex'in konumu, onu ilk yaratan ham vertex'in konumudur. Böylece kaynak koordinatlar hiçbir zaman değiştirilmez veya ortalaması alınmaz.
</details>

<details><summary>Kenar neden <code>(min &lt;&lt; 32) | max</code> ile tek bir 64-bit sayıya paketleniyor?</summary>
Sıralama ve "aynı kenarı bul" tek karşılaştırmayla olur. <code>A→B</code> ve <code>B→A</code> aynı anahtarı verir, yönü ayrıca <code>forward</code> bayrağı taşır.
</details>

<details><summary>Çökmüş yüz neden kenar tablosuna hiç girmiyor?</summary>
İki köşesi aynıysa <code>(p,q)</code> ve <code>(q,p)</code> aynı kenara düşer. Yüz aynı kenarı iki kez kullanmış gibi görünür ve sahte bir "iki kullanımlı" sağlıklı kenar yaratırdı.
</details>

<details><summary>CSR nedir, neden <code>vector&lt;vector&gt;</code> değil?</summary>
Tüm kullanımlar tek bir dizide durur, <code>edgeUseOffsets</code> hangi kenarın nereden başladığını söyler. Milyonlarca küçük vektör yerine tek bellek bloğu: hem hızlı hem önbellek dostu.
</details>

**Dene:** `tests/test_topology.cpp` içinde `TinyJitterStillWelds` ve `LargeJitterDoesNotWeld` testlerini oku. Sapma ne kadar olunca vertex'ler birleşmeyi bırakıyor ve neden? Bölüm 9'daki mutasyon deneylerini de burada yap.

## 6. `analysis.hpp` ve `statistics.cpp`

**Amaç:** Analizlerin ortak arayüzü ve ilk analiz: sayılar, bbox, alan, hacim.

**Okurken bak:** `AnalysisContext` (mesh, topoloji, iptal, ilerleme), `tick` lambda'sı, iki geçiş (bbox, sonra alan + hacim), `NeumaierSum`, `reliable`.

**Kendine sor**

<details><summary>Neden <code>stop_token</code> ve <code>progress</code> var, CLI neden boş bırakıyor?</summary>
Uzun analizde arayüzün donmaması ve iptal edilebilmesi için. Sonradan eklemek tüm analizlerin imzasını değiştirmek demek olurdu, bu yüzden baştan arayüzde. CLI'ın buna ihtiyacı yok, görüntüleyici kullanacak.
</details>

<details><summary><code>tick</code> neden her yüzde değil, her 65.536 yüzde bir kontrol ediyor?</summary>
İptal ve ilerleme kontrolü her yüzde yapılsaydı döngüyü yavaşlatırdı. Seyrek kontrol maliyeti ihmal edilebilir yapar.
</details>

<details><summary>Hacim neden bbox merkezine göre hesaplanıyor?</summary>
Orijine göre hesaplansa, orijinden uzak bir modelde çok büyük ve birbirini götüren terimler yuvarlama hatası üretirdi. Merkeze göre terimler küçük kalır.
</details>

<details><summary>Neumaier toplama neden var?</summary>
Milyonlarca terim toplarken, büyük bir toplama eklenen küçük terimin bir kısmı yuvarlanıp kaybolur. Telafi terimi kaybolan kısmı biriktirir ve sonunda geri ekler.
</details>

<details><summary>Hacim güvenilir değilse neden sayı verilmiyor?</summary>
Açık bir mesh'te sonuç referans noktasına göre değişir, yani anlamsızdır. Yanlış bir sayı göstermektense nedenini söyleyen bir uyarı daha dürüsttür.
</details>

## 7. `validation.cpp`

**Amaç:** "Bu mesh'te ne yanlış ve nerede?" sorusuna cevap vermek.

**Okurken bak:** `Bucket` (sayaç + ilk N örnek), `wants` (mesaj sadece saklanacaksa kurulur), üç geçiş, `DisjointSets`, en sondaki durum (`Failed`/`Warnings`/`Passed`) kararı.

**Kendine sor**

<details><summary><code>wants(bucket)</code> ne işe yarıyor?</summary>
Milyonlarca boundary kenar olabilir. Mesaj metni (string) yalnızca saklanacak ilk N sorun için üretilir, geri kalanı sadece sayılır.
</details>

<details><summary>Çökmüş üçgen testi neden <code>|cross| / en uzun kenar²</code> oranına bakıyor?</summary>
Bu oran boyutsuzdur, yani ölçekten bağımsızdır. Mutlak bir alan eşiği milimetre ve kilometre ölçeğinde aynı anlama gelmezdi. <code>DegenerateDetectionIsScaleIndependent</code> testi bunu 1e-3'ten 1e6'ya kadar dener.
</details>

<details><summary>Union-find (<code>DisjointSets</code>) ne yapıyor?</summary>
Yüzleri gruplar: ortak kenarı olan yüzler aynı gruba birleştirilir, grup sayısı bağlı bileşen sayısıdır. <code>find</code> yolu kısalttığı için neredeyse sabit zamandır.
</details>

<details><summary>Bileşenler neden ortak <em>kenar</em> üzerinden bağlanıyor?</summary>
Yalnızca bir köşede değen iki küp fiziksel olarak ayrı parçadır. <code>CubesTouchingOnlyAtACornerStayTwoComponents</code> testi bunu gösterir.
</details>

<details><summary><code>is_watertight</code> ile <code>inconsistent_winding</code> neden bağımsız?</summary>
Hiç delik olmayan bir mesh'te bir yüz yine de ters olabilir. Bunlar ayrı hasar türleridir: <code>flipped_face.stl</code> için <code>is_watertight = 1</code> ama 3 tutarsız kenar var.
</details>

<details><summary>Euler karakteristiği (<code>V − E + F</code>) ne söylüyor?</summary>
Kapalı tek parçalı yüzeyde <code>2 − 2·delik_sayısı</code>: küp 2, simit 0. Açık küp 1 çıkar (delikli disk gibi). <code>TorusHasEulerCharacteristicZero</code> testine bak.
</details>

## 8. `json_writer.hpp`

Dosyanın ortasındaki `Builder` sınıfı JSON'un üç zor yerini tek bir yere toplar: virgül, girinti ve `"anahtar":` ayrımı. Önce `separator()` ve `beforeValue()` fonksiyonlarını oku: virgülü kim, ne zaman koyuyor? Sonra `toJson` fonksiyonunu oku; o yalnızca "şu alanı, sonra şunu yaz" diyen düz bir liste.

Okurken sor:
- `afterKey_` bayrağı olmasa `"value": 4` çıktısı nasıl bozulurdu?
- Sayıyı neden `operator<<` ile değil `std::to_chars` ile yazıyoruz? (İpucu: `std::cout` varsayılan olarak 6 anlamlı hane basar; geri okuyunca aynı sayıyı elde edebilir misin?)
- Bir metindeki `ü` baytı (Windows'ta `ü`) neden `�` olur? Geçersiz UTF-8 dosya yolu neden tüm JSON'u bozabilirdi?
- `utf8Length` içinde `E0` ve `F0` için neden ayrı `b1` kontrolü var? (Aşırı uzun kodlama: `/` karakterini 3 baytla yazmak.)

**Dene:**
- `./build/meshcheck data/open_cube.stl --json - | python3 -m json.tool | head -30`. Python senin yazıcının çıktısını okuyabiliyor mu?
- `./build/meshcheck data/open_cube.stl --json - --max-issues 1`. Kaç `boundary_edge` kaldı, toplam sayı nerede duruyor?
- `tests/json_check.hpp` dosyasına göz at: yazıcının çıktısını doğrulamak için neden ayrı, katı bir okuyucu yazdık?

## 9. `cli/src/cli.cpp` ve `cli/main.cpp`

`main.cpp` dört satır: argümanları `vector<string>` yapıp `run`'a verir. Asıl iş `cli.cpp`'de. `parseArgs` yalnızca argümanları yorumlar, `run` işi yapar. İkisini böldük çünkü `parseArgs`'ı dosya olmadan, `run`'ı da süreç başlatmadan test edebiliyoruz.

Okurken bak:
- `run` içindeki `std::vector<std::unique_ptr<IAnalysis>>`. Farklı analizler aynı arayüz arkasında bir döngüyle çalışır, yeni analiz eklemek tek satırdır.
- `parseArgs`: `--json --max-issues 5` neden hata veriyor? Kodun hangi satırı bunu engelliyor?
- Dosyanın sonundaki çıkış kodu döngüsü. Açık bir küp neden 1, olmayan bir dosya neden 2 veriyor?

**Dene:**
```bash
for f in cube_binary open_cube flipped_face; do ./build/meshcheck data/$f.stl > /dev/null; echo "$f -> $?"; done
./build/meshcheck yok.stl; echo $?
./build/meshcheck; echo $?
./build/meshcheck data/open_cube.stl --max-issues 0 --json - | grep -c boundary_edge
```
Son komut 2 basar, 0 değil. Hangi iki satır eşleşiyor? (Birincisi metric'in adı, ikincisi kısaltma bilgisi: `showing 0 of 4`.)

## 10. Mutasyon deneyleri

Kodu bilerek bozup hangi testin yakaladığına bakmak, testlerin neyi gerçekten ölçtüğünü anlamanın en hızlı yoludur. Aşağıdaki sonuçlar denendi. Her denemeden sonra değişikliği geri al (`git restore dosya`).

| # | Değişiklik | Ne olur? |
|---|---|---|
| 1 | `topology.cpp`: `relTolerance * diagonal` → `relTolerance * 1.0` | Yalnızca `Topology.ToleranceIsScaleIndependent` kırılır |
| 2 | `topology.cpp`: `const CellKey b{...}` → `const CellKey b = a;` (yalnızca kendi hücresine bak) | Welding'e dayanan çok sayıda test kırılır |
| 3 | `statistics.cpp`: `center = (lo + hi) * 0.5` → `Vec3d{0, 0, 0}` | Yalnızca `Statistics.VolumeSurvivesLargeCoordinateOffset` kırılır |
| 4 | `topology.hpp`: `edgeKind` içinde `==` → `!=` | Çok sayıda test kırılır (EdgeKind, Statistics, Validation) |
| 5 | `validation.hpp`: `degenerateRatio = 1e-6` → `0.0` | Yalnızca `Validation.ExtremeSliverIsDegenerate` kırılır |
| 6 | `topology.cpp`: `wf[k] < wf[(k + 1) % 3]` → `>` | **Hiçbir test kırılmaz** |
| 7 | `cli.cpp`: çıkış kodu döngüsünde `Warnings` koşulunu sil | `CliRun.MeshProblemsExitOne` ve üç test daha kırılır |
| 8 | `cli.cpp`: `validationOptions.maxIssuesPerCode = opt.maxIssues;` satırını sil | İki `CliMaxIssues` testi kırılır |
| 9 | `cli.cpp`: `if (!jsonToStdout)` koşulunu kaldır (metin hep basılsın) | `--json -` çıktısı JSON olmaktan çıkar, beş test kırılır |
| 10 | `json_writer.hpp`: `utf8Length` içinde `b1 < 0xA0` → `b1 < 0x80` | `JsonWriter.InvalidUtf8BecomesReplacementCharacter` kırılır |
| 11 | `obj_importer.cpp`: fan'da `{refs[0], refs[k], refs[k + 1]}` → `{refs[0], refs[k + 1], refs[k]}` | Çok sayıda `ObjParse` testi kırılır (hacim işaret değiştirir) |
| 12 | `obj_importer.cpp`: negatif indekste `vertexCount + idx` → `vertexCount + idx + 1` | Üç test kırılır (negatif indeks testleri ve `cube_negative.obj`) |
| 13 | `obj_importer.cpp`: dosya sonu kontrolünde `>` → `>=` | Çok sayıda test kırılır: geçerli bir dosyada en büyük indeks vertex sayısına eşittir |
| 14 | `obj_importer.cpp`: `0` indeksi hatasını sil | Yalnızca `ObjParse.ErrorsCarryTheLineNumber` kırılır |

Altıncısı düşünmeye değer: `forward` bayrağının mutlak anlamı (kenarı küçük indeksten büyüğe mi dolaşıyor) hiçbir testte kontrol edilmiyor, yalnızca iki kullanımın birbirine göre aynı mı zıt mı olduğuna bakılıyor. Bu bir test boşluğu mu, yoksa tüm mantık göreli olduğu için sorun değil mi? Kendi cevabını bul.

3 numaralı deney bir örnek: test ilk yazıldığında ofset tam sayıydı ve orijine göre hesaplama da testi geçiyordu, yani test zayıftı. Zayıflık ancak kodu bozunca fark edildi ve test güçlendirildi. Mutasyon denemek bu yüzden değerlidir.

## 11. `tools/meshbench.cpp` (isteğe bağlı, 30 dk)

Ürünün parçası değil, ama "yavaş mı, neden?" sorusunu sayıyla cevaplamak için var. Okurken bak: `runOnce` (dört aşama ayrı zamanlanıyor), `Fingerprint` (çalışmalar arasında sonuç değişmediğinin kontrolü), `median`, `peakRssMiB`.

Kendine sor:
- Süreyi neden tek çalışmayla değil, birkaç çalışmanın medyanıyla raporluyoruz?
- Hızlı ama yanlış sonuç veren bir değişikliği bu araç nasıl yakalar? (`Fingerprint`.)
- Peak RSS neden her dosya için ayrı süreçte ölçülüyor?

Dene:
```bash
python3 tools/gen_bench_data.py data/bench
./build/meshbench data/bench/torus_closed.stl
./build/meshbench data/bench/torus_shuffled.stl
```
İkisinin `topology` satırını karşılaştır. Aynı mesh, aynı üçgenler; fark yalnızca yüzlerin sırası. Neden bu kadar fark ediyor? (İpucu: welding hash grid'e, kenar tablosu sıralamaya dayanıyor. Bellekte birbirine yakın erişimler ne kazandırır?) Bu bir ölçüm sorusu: cevabı tahmin etmeden önce `perf` ya da `gprof` ile bak.

## 12. `obj_importer.cpp` ve `importer.hpp`

Önce `stl_importer.cpp`'yi (bölüm 4) bitir, sonra bunu oku. İki dosyayı yan yana tutmak asıl dersi verir: iki biçim neresinde benzer, neresinde farklı?

**Okurken bak:**
- `parseObj` içindeki iç döngü: mantıksal satır nasıl oluşuyor? (`\` ile biten satırlar bir sonrakiyle birleşiyor, `joined` tamponu yalnızca o durumda kullanılıyor.)
- `f` işleme: köşe başvurusu `parseVertexRef` ile okunuyor, negatif indeks hemen, pozitif indeks dosya sonunda kontrol ediliyor (`maxPositive`, `maxPositiveLine`).
- Fan: `{refs[0], refs[k], refs[k + 1]}`.
- `importer.hpp`: hangi metot sanal, hangisi değil, neden?

**Kendine sor**

<details><summary>Negatif indeks neden hemen çözülüyor da pozitif indeks dosya sonunda kontrol ediliyor?</summary>
Negatif indeks "şimdiye kadar tanımlananlara göre" demektir: yüzün yazıldığı andaki vertex sayısı bilinmeden anlamı yoktur, sonra çözmek mümkün değildir. Pozitif indeks ise mutlaktır ve vertex'ten önce yazılmış bir yüzde de geçerli olabilir. Dosya bitmeden "aralık dışı" demek doğru olmaz. Tek sayaçla (en büyük pozitif indeks ve satırı) hem doğru kontrol hem iyi hata mesajı sağlanıyor, her yüz için satır numarası saklamak gerekmiyor.
</details>

<details><summary>Fan üçgenleme dönüş yönünü neden koruyor, ne zaman yanlış?</summary>
<code>(v0, vi, vi+1)</code> üçgenlerinin hepsi çokgenle aynı yöne döner, yani dışa bakan bir dörtgen iki dışa bakan üçgen olur. Çokgen dışbükey değilse bazı üçgenler çokgenin dışına taşar ve alan yanlış çıkar; <code>v0</code> içbükey bir köşedeyse ters yönlü üçgenler bile oluşur. Dışbükey ve düzlemsel olmayan çokgenler için ear clipping gerekir.
</details>

<details><summary><code>IMeshImporter::load</code> neden sanal değil?</summary>
Dosyayı okumanın biçimle ilgisi yok: iki importer için de aynı. Sanal yapsaydık aynı kodu iki yerde yazardık ya da birini diğerine bağımlı yapardık. Sanal olan tek şey biçime özgü kısım, yani <code>parse</code>. Bu kalıba "şablon metot" denir.
</details>

<details><summary>Arayüz neden OBJ'den önce yazılmadı?</summary>
Tek biçimle neye ihtiyaç duyulacağı bilinmiyordu. İkinci biçim gelince ortak olan (dosyayı okumak, uzantıya göre seçmek) ve farklı olan (ayrıştırma) açıkça ayrıldı. Önceden yazılsaydı büyük olasılıkla yanlış şekilde olurdu.
</details>

**Dene**
```bash
for f in cube_quads cube_negative cube_full_syntax; do ./build/meshcheck data/$f.obj | grep -E "vertex_count|surface_area|signed_volume"; done
./build/meshcheck data/cube_binary.stl | grep -E "vertex_count"
```
İki biçimde `vertex_count` neden 8 ve 36, ama `welded_vertex_count` ikisinde de 8?

```bash
printf 'v 0 0 0\nv 1 0 0\nv 0 1 0\nf 1 2 9\n' > bad.obj; ./build/meshcheck bad.obj; echo $?
./build/meshcheck model.ply; echo $?
```
Hata mesajlarını oku: hangisi satır numarası söylüyor, hangisi desteklenen biçimleri sayıyor, çıkış kodu kaç?

## 13. Sonrası

Her şeyi bitirince kendi kendine şu soruyu sor: `meshcheck model.stl` çalıştığında, dosyanın baytları ekrandaki her sayıya hangi adımlardan geçerek ulaştı? Cevabı kâğıda çizebiliyorsan projeyi sahiplenmişsindir.
