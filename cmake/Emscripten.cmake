# WebAssembly derlemesi (emcmake cmake ...). Native derlemeyi etkilemez.
# Testler ve meshcheck Node altinda calisir.

# libc++ std::stop_token'i henuz deneysel sayiyor.
add_compile_options(-fexperimental-library)
add_link_options(
  -fexperimental-library
  -sNODERAWFS=1              # Node: gercek dosya sistemi
  -sALLOW_MEMORY_GROWTH=1
  -sSTACK_SIZE=1MB           # varsayilan 64 KB
  -sEXIT_RUNTIME=1)
