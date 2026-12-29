# Web görüntüleyici

Karar: görüntüleyici web tabanlı. `meshkit_core` WebAssembly'ye derlenir, çizim Three.js ile yapılır.
ROADMAP'teki v1 "GLFW + OpenGL + Dear ImGui" maddesinin yerini alır. Algoritmalar JS'te yeniden
yazılmaz; görülen şey çalışan C++ kodudur.

| Faz | İçerik | Durum |
|---|---|---|
| 0 | WASM denemesi | bitti |
| 1 | Mesh gösterme ve temel istatistikler | |
| 2 | Vertex, kenar, yüz seçimi | |
| 3 | Welding | |
| 4 | Topoloji ve validation vurguları | |
| 5 | Kesit | |

## WASM derlemesi

Emscripten 3.1.58 ile denendi.

```bash
emcmake cmake -S . -B build-wasm -DCMAKE_BUILD_TYPE=Release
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

Henüz denenmedi: tarayıcıda Web Worker içinde çalıştırma (Faz 1).
