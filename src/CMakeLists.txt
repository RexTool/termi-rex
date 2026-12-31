set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_library(
    termi_rex_core
    STATIC
    core/json.cpp
    core/config.cpp
    core/command_parser.cpp
    document/document.cpp
    document/note_store.cpp
    ai/http_client.cpp
    ai/providers.cpp
    ai/note_ai_service.cpp
    component/editor_buffer.cpp
    component/mascot.cpp
    dom/editor_view.cpp
)

target_include_directories(
    termi_rex_core
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_link_libraries(
    termi_rex_core
    PUBLIC
    ftxui::component
    ftxui::dom
    ftxui::screen
    SQLite::SQLite3
    Threads::Threads
    ${CMAKE_DL_LIBS}
)

if(CURL_FOUND)
    target_compile_definitions(termi_rex_core PRIVATE TERMI_REX_HAS_CURL=1)
    target_link_libraries(termi_rex_core PRIVATE CURL::libcurl)
endif()

add_executable(app main.cpp)
target_link_libraries(app PRIVATE termi_rex_core)
