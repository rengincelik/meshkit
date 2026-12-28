include(GoogleTest)

add_executable(meshkit_tests
  test_vec3.cpp
  test_result.cpp
  test_stl_importer.cpp
  test_obj_importer.cpp
  test_importer.cpp
  test_topology.cpp
  test_statistics.cpp
  test_validation.cpp
  test_json_writer.cpp
  test_cli.cpp
  test_slice.cpp)
target_link_libraries(meshkit_tests PRIVATE meshkit_core meshkit_cli GTest::gtest_main)
target_compile_definitions(meshkit_tests PRIVATE
  MESHKIT_TEST_DATA_DIR="${PROJECT_SOURCE_DIR}/data")
gtest_discover_tests(meshkit_tests)
