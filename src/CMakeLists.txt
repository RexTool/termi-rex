set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_library(
    termi_rex_core
    STATIC
    core/json.cpp
    core/config.cpp
    core/setup_wizard.cpp
    core/command_parser.cpp
    document/document.cpp
    document/note_store.cpp
    document/buffer_manager.cpp
    ai/http_client.cpp
    ai/providers.cpp
    ai/note_ai_service.cpp
    ai/voice_service.cpp
    component/editor_buffer.cpp
    component/mascot.cpp
    dom/editor_view.cpp
)

target_include_directories(
    termi_rex_core
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

if(APPLE)
    foreach(_tgt SQLite3::SQLite3 CURL::libcurl)
        if(TARGET ${_tgt})
            get_target_property(_inc ${_tgt} INTERFACE_INCLUDE_DIRECTORIES)
            if(_inc MATCHES "\\.sdk/usr/include$")
                set_target_properties(${_tgt} PROPERTIES INTERFACE_INCLUDE_DIRECTORIES "")
            endif()
        endif()
    endforeach()
endif()

target_link_libraries(
    termi_rex_core
    PUBLIC
    ftxui::component
    ftxui::dom
    ftxui::screen
    SQLite3::SQLite3
    Threads::Threads
    ${CMAKE_DL_LIBS}
)

if(CURL_FOUND)
    message(STATUS "Termi-Rex: libcurl enabled for HTTP AI providers")
    target_compile_definitions(termi_rex_core PRIVATE TERMI_REX_HAS_CURL=1)
    target_link_libraries(termi_rex_core PRIVATE CURL::libcurl)
else()
    message(STATUS "Termi-Rex: libcurl not found; HTTP AI providers disabled")
endif()

add_executable(app main.cpp)
target_link_libraries(app PRIVATE termi_rex_core)
target_compile_definitions(app PRIVATE TERMI_REX_VERSION="${PROJECT_VERSION}")

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(termi_rex_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(app PRIVATE -Wall -Wextra -Wpedantic)
endif()
