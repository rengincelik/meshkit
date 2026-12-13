include(GoogleTest)

add_executable(meshkit_tests test_vec3.cpp test_result.cpp)
target_link_libraries(meshkit_tests PRIVATE meshkit_core GTest::gtest_main)
gtest_discover_tests(meshkit_tests)
