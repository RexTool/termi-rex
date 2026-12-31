add_library(termi_rex_test_plugin SHARED plugin_sample.cpp)
set_target_properties(termi_rex_test_plugin PROPERTIES PREFIX "")

add_executable(
    termi_rex_tests
    test_main.cpp
    test_core.cpp
    test_document.cpp
    test_ai.cpp
    test_ui.cpp
)

target_link_libraries(
    termi_rex_tests
    PRIVATE
    termi_rex_core
)

target_compile_definitions(
    termi_rex_tests
    PRIVATE
    TERMI_REX_TEST_PLUGIN_PATH="$<TARGET_FILE:termi_rex_test_plugin>"
)

add_dependencies(termi_rex_tests termi_rex_test_plugin)
add_test(NAME termi_rex_unit_tests COMMAND termi_rex_tests)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(termi_rex_tests PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(termi_rex_test_plugin PRIVATE -Wall -Wextra -Wpedantic)
endif()
