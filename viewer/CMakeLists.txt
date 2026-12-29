# Web görüntüleyici (isteğe bağlı: -DMESHKIT_BUILD_VIEWER=ON).
# Native derlemede yalnızca sahne katmanı ve testi derlenir; Emscripten'de tarayıcı modülü de.

add_library(meshkit_viewer_scene STATIC src/scene.cpp src/inspect.cpp src/weld.cpp src/problems.cpp src/slice.cpp)
target_include_directories(meshkit_viewer_scene PUBLIC include)
target_link_libraries(meshkit_viewer_scene PUBLIC meshkit_core)
if(MSVC)
  target_compile_options(meshkit_viewer_scene PRIVATE /W4 /permissive-)
else()
  target_compile_options(meshkit_viewer_scene PRIVATE -Wall -Wextra -Wpedantic -Wconversion)
endif()

if(EMSCRIPTEN)
  # Üst dizindeki Node'a özgü bağlama seçenekleri (NODERAWFS) tarayıcıda çalışmaz.
  set_property(DIRECTORY PROPERTY LINK_OPTIONS "")

  add_executable(meshkit_wasm wasm/bindings.cpp)
  target_link_libraries(meshkit_wasm PRIVATE meshkit_viewer_scene)
  target_link_options(meshkit_wasm PRIVATE
    -fexperimental-library
    --bind
    -sMODULARIZE=1
    -sEXPORT_ES6=1
    -sENVIRONMENT=web,worker
    -sFILESYSTEM=0
    -sALLOW_MEMORY_GROWTH=1
    -sMAXIMUM_MEMORY=4GB
    -sSTACK_SIZE=1MB)
  set_target_properties(meshkit_wasm PROPERTIES
    OUTPUT_NAME meshkit
    SUFFIX .mjs
    RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/viewer/site)

  # Statik dosyalar modülün yanına kopyalanır: build/viewer/site tek başına sunulabilir.
  foreach(file index.html style.css app.js worker.js weld.js problems.js slice.js)
    configure_file(web/${file} ${CMAKE_BINARY_DIR}/viewer/site/${file} COPYONLY)
  endforeach()
  configure_file(${PROJECT_SOURCE_DIR}/data/cube_quads.obj
    ${CMAKE_BINARY_DIR}/viewer/site/samples/cube.obj COPYONLY)
  configure_file(${PROJECT_SOURCE_DIR}/data/non_manifold.stl
    ${CMAKE_BINARY_DIR}/viewer/site/samples/non_manifold.stl COPYONLY)
  configure_file(${PROJECT_SOURCE_DIR}/data/damaged.obj
    ${CMAKE_BINARY_DIR}/viewer/site/samples/damaged.obj COPYONLY)
  configure_file(web/near_miss.obj ${CMAKE_BINARY_DIR}/viewer/site/samples/near_miss.obj COPYONLY)
endif()
