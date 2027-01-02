cmake_minimum_required(VERSION 3.24)

project(ZimaCadCpp LANGUAGES CXX)

set(ZIMA_MSVC_SHOWINCLUDES_PREFIX "" CACHE STRING "Verified compiler include prefix for Ninja")
if(MSVC AND ZIMA_MSVC_SHOWINCLUDES_PREFIX)
    # CMake's AUTO decoder can use the OEM code page for a redirected UTF-8
    # compiler stream. The release builder probes the actual emitted bytes.
    set(CMAKE_CXX_CL_SHOWINCLUDES_PREFIX "${ZIMA_MSVC_SHOWINCLUDES_PREFIX}")
    set(CMAKE_CL_SHOWINCLUDES_PREFIX "${ZIMA_MSVC_SHOWINCLUDES_PREFIX}")
endif()

file(READ "${CMAKE_SOURCE_DIR}/../VERSION" ZIMA_BUILD_ID)
string(STRIP "${ZIMA_BUILD_ID}" ZIMA_BUILD_ID)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/../VERSION")
if(NOT ZIMA_BUILD_ID MATCHES "^[0-9][0-9][0-9][0-9][01][0-9][0-3][0-9][0-9][0-9]$" OR ZIMA_BUILD_ID MATCHES "00$")
    message(FATAL_ERROR "VERSION must use YYYYMMDDNN with sequence 01-99")
endif()

include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(ZIMA_BUILD_TESTS "Build the C++ contract tests" ON)
set(ZIMA_QT_SDK_ROOT "" CACHE PATH "Complete official Qt SDK; empty selects the normal platform SDK")
if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND NOT ZIMA_QT_SDK_ROOT)
    if(DEFINED ENV{ZIMA_QT_SDK_ROOT} AND NOT "$ENV{ZIMA_QT_SDK_ROOT}" STREQUAL "")
        set(ZIMA_QT_SDK_ROOT "$ENV{ZIMA_QT_SDK_ROOT}")
    else()
        set(ZIMA_QT_SDK_ROOT "${CMAKE_SOURCE_DIR}/../build/native-sdk/qt-6.11.0")
    endif()
endif()
if(ZIMA_QT_SDK_ROOT)
    if(NOT EXISTS "${ZIMA_QT_SDK_ROOT}/lib/cmake/Qt6/Qt6Config.cmake")
        message(FATAL_ERROR "ZIMA_QT_SDK_ROOT must identify a complete Qt SDK")
    endif()
    # Component caches from another kit must never survive a deliberate SDK change.
    get_cmake_property(qt_cached_variables CACHE_VARIABLES)
    foreach(qt_cached_variable IN LISTS qt_cached_variables)
        if(qt_cached_variable MATCHES "^Qt6.*_DIR$")
            unset(${qt_cached_variable} CACHE)
        endif()
    endforeach()
    set(Qt6_DIR "${ZIMA_QT_SDK_ROOT}/lib/cmake/Qt6" CACHE PATH "Selected Qt SDK" FORCE)
    list(PREPEND CMAKE_PREFIX_PATH "${ZIMA_QT_SDK_ROOT}")
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets Svg Network)
find_package(Qt6 REQUIRED COMPONENTS WebEngineWidgets WebChannel Quick)
find_package(Qt6 REQUIRED COMPONENTS Pdf PdfWidgets PrintSupport)
find_package(Qt6 6.8 REQUIRED COMPONENTS Multimedia)
if(ZIMA_QT_SDK_ROOT AND NOT Qt6_VERSION VERSION_EQUAL "6.11.0")
    message(FATAL_ERROR "The selected SDK must match the shared Qt 6.11.0 dependency pin")
endif()

# Keep the credential backend separate from the application and build one
# pinned QtKeychain implementation on both platforms, without its demo or tests.
function(zima_add_keychain)
    set(BUILD_WITH_QT6 ON)
    set(BUILD_TRANSLATIONS OFF)
    set(BUILD_TESTING OFF)
    set(BUILD_TEST_APPLICATION OFF)
    set(BUILD_SHARED_LIBS OFF)
    add_subdirectory(third_party/qtkeychain EXCLUDE_FROM_ALL)
endfunction()
zima_add_keychain()
add_library(zima_browser_store browser/bookmarks.cpp browser/bookmarks.hpp)
target_link_libraries(zima_browser_store PUBLIC Qt6::Core Qt6::Gui)
set_target_properties(zima_browser_store PROPERTIES AUTOMOC ON)
target_compile_options(zima_browser_store PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
if(ZIMA_BUILD_TESTS)
    add_executable(zima_browser_bookmarks_tests tests/browser_bookmarks_tests.cpp)
    target_link_libraries(zima_browser_bookmarks_tests PRIVATE zima_browser_store)
    target_compile_options(zima_browser_bookmarks_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_browser_bookmarks COMMAND zima_browser_bookmarks_tests)
endif()
# Debian Qt 6.8 exports CorePrivate from Core; newer kits split its config.
if(NOT TARGET Qt6::CorePrivate)
    find_package(Qt6 REQUIRED COMPONENTS CorePrivate)
endif()
find_package(OpenSSL 3 REQUIRED COMPONENTS Crypto)
find_package(zstd CONFIG REQUIRED)
find_package(ZLIB REQUIRED)
find_package(OpenCASCADE REQUIRED)
set(ZIMA_OCCT_VERSION
    "${OpenCASCADE_MAJOR_VERSION}.${OpenCASCADE_MINOR_VERSION}.${OpenCASCADE_MAINTENANCE_VERSION}")
if(NOT ZIMA_OCCT_VERSION VERSION_EQUAL 8.0.2)
    message(FATAL_ERROR
        "ZIMA-CAD requires the shared OpenCASCADE 8.0.2 SDK; found ${ZIMA_OCCT_VERSION}")
endif()
set(ZIMA_OCCT_PATCH "${CMAKE_SOURCE_DIR}/../tools/dependencies/occt-gauss-large-spans.patch")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_OCCT_PATCH}")
file(SHA256 "${ZIMA_OCCT_PATCH}" ZIMA_OCCT_PATCH_SHA256)
set(ZIMA_OCCT_PROVENANCE "${OpenCASCADE_INSTALL_PREFIX}/share/opencascade/zima-sdk.json")
if(NOT EXISTS "${ZIMA_OCCT_PROVENANCE}")
    message(FATAL_ERROR "Rebuild the native OCCT SDK with the shared Gauss interval patch; see tools/dependencies/README.md")
endif()
file(READ "${ZIMA_OCCT_PROVENANCE}" ZIMA_OCCT_SDK_JSON)
string(JSON ZIMA_OCCT_INSTALLED_VERSION GET "${ZIMA_OCCT_SDK_JSON}" version)
if(NOT ZIMA_OCCT_INSTALLED_VERSION VERSION_EQUAL ZIMA_OCCT_VERSION)
    message(FATAL_ERROR "The OCCT provenance version does not match the selected SDK")
endif()
string(JSON ZIMA_OCCT_INSTALLED_PATCH_SHA256 GET "${ZIMA_OCCT_SDK_JSON}" gauss_large_spans_patch_sha256)
if(NOT ZIMA_OCCT_INSTALLED_PATCH_SHA256 STREQUAL ZIMA_OCCT_PATCH_SHA256)
    message(FATAL_ERROR "The native OCCT SDK patch differs from this source checkout; rebuild the SDK")
endif()
find_package(nlohmann_json 3.11 REQUIRED)
add_library(zima_simdjson STATIC third_party/simdjson/simdjson.cpp)
target_include_directories(zima_simdjson SYSTEM PUBLIC third_party/simdjson)
set_target_properties(zima_simdjson PROPERTIES POSITION_INDEPENDENT_CODE ON)
find_package(Freetype REQUIRED)
find_package(harfbuzz CONFIG REQUIRED)
if(ZIMA_BUILD_TESTS)
    add_executable(zima_cpp_portable_settings_tests tests/portable_settings_tests.cpp app/application_settings.cpp cli/settings.cpp)
    target_link_libraries(zima_cpp_portable_settings_tests PRIVATE zima_command_host Qt6::Widgets)
    add_test(NAME zima_cpp_portable_settings COMMAND zima_cpp_portable_settings_tests -platform offscreen)
endif()

# Informational development identity. Release packaging verifies this against
# the committed source exported to its own clean staging checkout.
set(ZIMA_BUILD_COMMIT "unknown")
set(ZIMA_BUILD_MODIFIED true)
find_package(Git QUIET)
if(Git_FOUND)
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." OUTPUT_VARIABLE ZIMA_GIT_HEAD
        OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET RESULT_VARIABLE ZIMA_GIT_RESULT)
    if(ZIMA_GIT_RESULT EQUAL 0)
        set(ZIMA_BUILD_COMMIT "${ZIMA_GIT_HEAD}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=normal
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." OUTPUT_VARIABLE ZIMA_GIT_STATUS
            ERROR_QUIET RESULT_VARIABLE ZIMA_GIT_RESULT)
        if(ZIMA_GIT_RESULT EQUAL 0 AND ZIMA_GIT_STATUS STREQUAL "")
            set(ZIMA_BUILD_MODIFIED false)
        endif()
    endif()
endif()
if(DEFINED ZIMA_SOURCE_COMMIT)
    # Set only by the repository packager after exporting this commit's blobs.
    string(LENGTH "${ZIMA_SOURCE_COMMIT}" ZIMA_COMMIT_LENGTH)
    if(NOT ZIMA_COMMIT_LENGTH EQUAL 40 OR NOT ZIMA_SOURCE_COMMIT MATCHES "^[0-9a-f]+$")
        message(FATAL_ERROR "ZIMA_SOURCE_COMMIT must be a full Git commit ID")
    endif()
    set(ZIMA_BUILD_COMMIT "${ZIMA_SOURCE_COMMIT}")
    set(ZIMA_BUILD_MODIFIED false)
endif()
if(WIN32)
    set(ZIMA_BUILD_PLATFORM "windows-x64")
else()
    set(ZIMA_BUILD_PLATFORM "linux-${CMAKE_SYSTEM_PROCESSOR}")
endif()
configure_file(common/build_info.hpp.in generated/zima_build_info.hpp @ONLY)
configure_file(update/version.h.in generated/version.h @ONLY)
include_directories("${CMAKE_CURRENT_BINARY_DIR}/generated")
add_library(zima_update_client update/installationclient.cpp)
target_link_libraries(zima_update_client PUBLIC Qt6::Core)
target_include_directories(zima_update_client PUBLIC update)
set(ZIMA_UPDATE_SOURCES update/updatemain.cpp update/updatecore.cpp
    update/updatehttp.cpp update/updateinstall.cpp update/update.qrc)
add_executable(zima-cad-update ${ZIMA_UPDATE_SOURCES})
target_link_libraries(zima-cad-update PRIVATE Qt6::CorePrivate Qt6::Network OpenSSL::Crypto)
set_target_properties(zima-cad-update PROPERTIES AUTORCC ON)
if(WIN32 AND TARGET Qt6::QSchannelBackendPlugin)
    add_custom_command(TARGET zima-cad-update POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:zima-cad-update>/tls"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QSchannelBackendPlugin>"
            "$<TARGET_FILE_DIR:zima-cad-update>/tls/")
endif()
add_library(zima_update_ui update/updateservice.cpp update/updatespage.cpp)
target_link_libraries(zima_update_ui PUBLIC zima_update_client Qt6::Widgets Qt6::Network)
set_target_properties(zima_update_ui PROPERTIES AUTOMOC ON)
if(MSVC)
    target_compile_options(zima_update_ui PRIVATE /utf-8)
    target_compile_options(zima-cad-update PRIVATE /utf-8)
endif()
install(TARGETS zima-cad-update RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(ZIMA_BUILD_TESTS)
    add_executable(zima_update_test_helper ${ZIMA_UPDATE_SOURCES})
    target_compile_definitions(zima_update_test_helper PRIVATE ZIMA_UPDATE_TESTING)
    target_compile_options(zima_update_test_helper PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_link_libraries(zima_update_test_helper PRIVATE Qt6::CorePrivate Qt6::Network OpenSSL::Crypto)
    set_target_properties(zima_update_test_helper PROPERTIES AUTORCC ON)
    add_executable(zima_update_fixture tests/update-fixture.cpp)
    target_link_libraries(zima_update_fixture PRIVATE Qt6::Network)
    add_executable(zima_update_library_ui_tests tests/update_library_ui_tests.cpp)
    target_link_libraries(zima_update_library_ui_tests PRIVATE zima_update_ui Qt6::Widgets)
    target_compile_options(zima_update_library_ui_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_executable(zima_update_handoff_tests tests/update_handoff_tests.cpp update/updateservice.cpp)
    target_include_directories(zima_update_handoff_tests PRIVATE update)
    target_compile_definitions(zima_update_handoff_tests PRIVATE ZIMA_UPDATE_TESTING)
    target_compile_options(zima_update_handoff_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_link_libraries(zima_update_handoff_tests PRIVATE Qt6::Widgets Qt6::Network)
    set_target_properties(zima_update_handoff_tests PROPERTIES AUTOMOC ON)
endif()
if(WIN32)
    add_executable(zima-cad-launcher WIN32 ../tools/distribution/launcher-windows.cpp
        app/windows/zima-cad.rc)
    target_link_libraries(zima-cad-launcher PRIVATE shell32 user32)
    set_target_properties(zima-cad-launcher PROPERTIES OUTPUT_NAME "ZIMA-CAD"
        MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_library(zima_commands modules/commands/src/dispatcher.cpp)
target_include_directories(zima_commands PUBLIC modules/commands/include)
target_link_libraries(zima_commands PUBLIC nlohmann_json::nlohmann_json)

add_library(zima_ai ai/desktopprovider.cpp ai/aiprovider.h ai/codexprovider.h ai/codexprovider.cpp
    ai/aitools.cpp ai/aiaccess.cpp ai/aipreferences.cpp ai/dictation.cpp ai/dictation.h ai/ai.qrc)
target_include_directories(zima_ai PUBLIC ai)
target_link_libraries(zima_ai PUBLIC zima_commands Qt6::Gui Qt6::Multimedia Qt6::Network)
set_target_properties(zima_ai PROPERTIES AUTOMOC ON AUTORCC ON)
target_compile_options(zima_ai PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(zima_kernel_api STATIC modules/kernel_api/src/history_fingerprint.cpp
    modules/kernel_api/src/exact_surface.cpp modules/kernel_api/src/surface_contact.cpp)
target_include_directories(zima_kernel_api PUBLIC
    modules/kernel_api/include)

# Embed the same licensed font as the Qt resources; headless modeling must
# not depend on installed system fonts or on a GUI process.
set(ZIMA_SKETCH_FONT "${CMAKE_SOURCE_DIR}/../config/fonts/osifont-lgpl3fe.ttf")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_SKETCH_FONT}")
file(READ "${ZIMA_SKETCH_FONT}" ZIMA_SKETCH_FONT_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," ZIMA_SKETCH_FONT_BYTES "${ZIMA_SKETCH_FONT_HEX}")
file(WRITE "${CMAKE_CURRENT_BINARY_DIR}/sketch_font_data.cpp"
    "#include <span>\nnamespace zima::sketcher { std::span<const unsigned char> bundled_sketch_font() { static const unsigned char bytes[]={${ZIMA_SKETCH_FONT_BYTES}}; return bytes; } }\n")

add_library(zima_relation_program modules/document_core/src/relation_program.cpp)
target_include_directories(zima_relation_program PUBLIC modules/document_core/include)
target_compile_options(zima_relation_program PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(zima_sketcher
    modules/sketcher/src/equation_curve.cpp
    modules/symbols/src/definition.cpp
    modules/symbols/src/instance.cpp
    modules/symbols/src/placement.cpp
    modules/sketcher/src/sketch.cpp
    modules/sketcher/src/text_geometry.cpp
    modules/sketcher/src/vector_profile.cpp
    modules/sketcher/src/svg_geometry.cpp
    "${CMAKE_CURRENT_BINARY_DIR}/sketch_font_data.cpp"
    modules/sketcher/src/template_image.cpp
    modules/sketcher/src/rectilinear_template_solver.cpp
    modules/sketcher/src/sketch_trim.cpp
    modules/sketcher/src/curve_geometry.cpp
    modules/sketcher/src/curve_fillet.cpp
    modules/sketcher/src/external_curve_center.cpp
    modules/sketcher/src/profile_transfer.cpp
    modules/sketcher/src/curve_axis.cpp
    modules/sketcher/src/sketch_offset.cpp)
target_include_directories(zima_sketcher PUBLIC modules/sketcher/include modules/symbols/include)
target_compile_options(zima_sketcher PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(zima_sketcher
    PUBLIC zima_kernel_api nlohmann_json::nlohmann_json
    PRIVATE zima_relation_program Freetype::Freetype harfbuzz::harfbuzz Qt6::Core)

add_library(zima_symbols modules/symbols/src/file.cpp)
target_include_directories(zima_symbols PUBLIC modules/symbols/include)
target_link_libraries(zima_symbols PUBLIC zima_sketcher PRIVATE zima_document_core Qt6::Core nlohmann_json::nlohmann_json)
add_executable(zima_symbol_dxf_tool EXCLUDE_FROM_ALL tools/symbol_dxf_tool.cpp
    app/dxf/exchange.cpp app/dxf/geometry.cpp)
target_link_libraries(zima_symbol_dxf_tool PRIVATE zima_symbols zima_document_core Qt6::Gui)
add_executable(zima_symbol_catalog_tool tools/symbol_catalog_tool.cpp)
target_link_libraries(zima_symbol_catalog_tool PRIVATE zima_symbols zima_document_core Qt6::Gui)
add_executable(zima_symbol_library_tool tools/symbol_library_tool.cpp)
target_link_libraries(zima_symbol_library_tool PRIVATE zima_symbols Qt6::Gui)

# Embed the existing thread tables for the shared Qt-free catalog reader.
set(ZIMA_THREAD_CATALOG_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/thread_catalog_data.cpp")
file(WRITE "${ZIMA_THREAD_CATALOG_SOURCE}" "#include <string_view>\nnamespace zima::document { std::string_view bundled_thread_catalog(std::string_view standard) {\n")
foreach(ZIMA_THREAD_STANDARD metric whitworth pipe)
    if(ZIMA_THREAD_STANDARD STREQUAL "metric")
        set(ZIMA_THREAD_TABLE "metric_iso")
    elseif(ZIMA_THREAD_STANDARD STREQUAL "whitworth")
        set(ZIMA_THREAD_TABLE "whitworth_bsw")
    else()
        set(ZIMA_THREAD_TABLE "pipe_iso228")
    endif()
    set(ZIMA_THREAD_PATH "${CMAKE_SOURCE_DIR}/../resources/data/threads/${ZIMA_THREAD_TABLE}.tsv")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_THREAD_PATH}")
    file(READ "${ZIMA_THREAD_PATH}" ZIMA_THREAD_HEX HEX)
    string(REGEX REPLACE "(..)" "0x\\1," ZIMA_THREAD_BYTES "${ZIMA_THREAD_HEX}")
    file(APPEND "${ZIMA_THREAD_CATALOG_SOURCE}" "if (standard == \"${ZIMA_THREAD_STANDARD}\") { static const unsigned char bytes[]={${ZIMA_THREAD_BYTES}}; return {reinterpret_cast<const char*>(bytes),sizeof(bytes)}; }\n")
endforeach()
file(APPEND "${ZIMA_THREAD_CATALOG_SOURCE}" "return {}; } }\n")

set(ZIMA_KEYWAY_CATALOG_PATH "${CMAKE_SOURCE_DIR}/../resources/data/mech/keyways.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_KEYWAY_CATALOG_PATH}")
file(READ "${ZIMA_KEYWAY_CATALOG_PATH}" ZIMA_KEYWAY_CATALOG_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," ZIMA_KEYWAY_CATALOG_BYTES "${ZIMA_KEYWAY_CATALOG_HEX}")
set(ZIMA_KEYWAY_CATALOG_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/keyway_catalog_data.cpp")
file(WRITE "${ZIMA_KEYWAY_CATALOG_SOURCE}" "#include <string_view>\nnamespace zima::document { std::string_view bundled_keyway_catalog() { static const unsigned char bytes[]={${ZIMA_KEYWAY_CATALOG_BYTES}}; return {reinterpret_cast<const char*>(bytes),sizeof(bytes)}; } }\n")

add_library(zima_transition_core research/transition_surface.cpp research/transition_model.cpp research/transition_half.cpp research/transition_sheet.cpp research/transition_sketches.cpp)
target_include_directories(zima_transition_core PUBLIC research)
target_link_libraries(zima_transition_core PUBLIC zima_sketcher)

set(ZIMA_GROOVE_CATALOG_PATH "${CMAKE_SOURCE_DIR}/../resources/data/mech/grooves.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_GROOVE_CATALOG_PATH}")
file(READ "${ZIMA_GROOVE_CATALOG_PATH}" ZIMA_GROOVE_CATALOG_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," ZIMA_GROOVE_CATALOG_BYTES "${ZIMA_GROOVE_CATALOG_HEX}")
set(ZIMA_GROOVE_CATALOG_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/groove_catalog_data.cpp")
file(WRITE "${ZIMA_GROOVE_CATALOG_SOURCE}" "#include <string_view>\nnamespace zima::document { std::string_view bundled_groove_catalog() { static const unsigned char bytes[]={${ZIMA_GROOVE_CATALOG_BYTES}}; return {reinterpret_cast<const char*>(bytes),sizeof(bytes)}; } }\n")

set(ZIMA_SPLINE_CATALOG_PATH "${CMAKE_SOURCE_DIR}/../resources/data/mech/splines.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_SPLINE_CATALOG_PATH}")
file(READ "${ZIMA_SPLINE_CATALOG_PATH}" ZIMA_SPLINE_CATALOG_HEX HEX)
string(REGEX REPLACE "(..)" "0x\\1," ZIMA_SPLINE_CATALOG_BYTES "${ZIMA_SPLINE_CATALOG_HEX}")
set(ZIMA_SPLINE_CATALOG_SOURCE "${CMAKE_CURRENT_BINARY_DIR}/spline_catalog_data.cpp")
file(WRITE "${ZIMA_SPLINE_CATALOG_SOURCE}" "#include <string_view>\nnamespace zima::document { std::string_view bundled_spline_catalog() { static const unsigned char bytes[]={${ZIMA_SPLINE_CATALOG_BYTES}}; return {reinterpret_cast<const char*>(bytes),sizeof(bytes)}; } }\n")

add_library(zima_document_core
    modules/document_core/src/stock_mass.cpp
    modules/document_core/src/figure_mass.cpp
    modules/document_core/src/versioned_file.cpp
    modules/document_core/src/sheet_transition.cpp
    modules/document_core/src/profile_serialization.cpp
    modules/document_core/src/feature_rotation_axis.cpp
    modules/document_core/src/feature_serialization.cpp
    modules/document_core/src/linked_sketch_source.cpp
    modules/document_core/src/projection_parameters.cpp
    modules/document_core/src/wrapping_parameters.cpp
    modules/document_core/src/feature_up_to.cpp
    modules/document_core/src/feature_result_geometry.cpp
    modules/document_core/src/part_document.cpp
    modules/document_core/src/part_history.cpp
    modules/document_core/src/part_sheet_history.cpp
    modules/document_core/src/helical_base_curve.cpp
    modules/document_core/src/pattern_path.cpp
    modules/document_core/src/hole_profiles.cpp
    modules/document_core/src/holes.cpp
    modules/document_core/src/bend.cpp
    modules/document_core/src/line_bend.cpp
    modules/document_core/src/sheet_rip.cpp
    modules/document_core/src/sheet_profile.cpp
    modules/document_core/src/mech_keyway.cpp
    modules/document_core/src/mech_spline.cpp
    modules/document_core/src/mech_gear.cpp
    modules/document_core/src/spline_catalog.cpp
    ${ZIMA_SPLINE_CATALOG_SOURCE}
    modules/document_core/src/mech_groove.cpp
    modules/document_core/src/mech_v_pulley.cpp
    modules/document_core/src/native_pitch_circle.cpp
    modules/document_core/src/groove_catalog.cpp
    "${ZIMA_GROOVE_CATALOG_SOURCE}"
    modules/document_core/src/keyway_catalog.cpp
    "${ZIMA_KEYWAY_CATALOG_SOURCE}"
    modules/document_core/src/sheet_state.cpp
    modules/document_core/src/sheet_form_definition.cpp
    modules/document_core/src/profile_targets.cpp
    modules/document_core/src/external_placement_source.cpp
    modules/document_core/src/appearance.cpp
    modules/document_core/src/body_history.cpp
    modules/document_core/src/fem_definition.cpp
    modules/document_core/src/truss_definition.cpp
    modules/document_core/src/render_definition.cpp
    modules/document_core/src/cam_definition.cpp
    modules/document_core/src/fem_condition.cpp
    modules/document_core/src/fem_presentation.cpp
    modules/document_core/src/section.cpp
    modules/document_core/src/tolerance_study.cpp
    modules/document_core/src/measurement_record.cpp
    modules/document_core/src/body_properties.cpp
    modules/document_core/src/flexibility_definition.cpp
    modules/document_core/src/body_flexibility.cpp
    modules/document_core/src/relations.cpp
    modules/document_core/src/named_views.cpp
    modules/document_core/src/metadata.cpp
    modules/document_core/src/sheet_metal_defaults.cpp
    modules/document_core/src/bending_tools.cpp
    modules/document_core/src/engineering_metadata.cpp
    modules/document_core/src/material_library.cpp
    modules/document_core/src/thread_catalog.cpp
    "${ZIMA_THREAD_CATALOG_SOURCE}"
    modules/document_core/src/document_session.cpp
    modules/document_core/src/file_relocation.cpp
    modules/document_core/src/dimension_identifiers.cpp
    modules/document_core/src/viewer_packet_json.cpp
    modules/document_core/src/cache_json_parser.cpp
    modules/document_core/src/cache_storage.cpp)
# Native document serialization exceeds the standard MSVC COFF section limit.
set_property(SOURCE modules/document_core/src/part_document.cpp APPEND PROPERTY
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>")
target_include_directories(zima_document_core PUBLIC
    modules/document_core/include)
target_link_libraries(zima_document_core
    PRIVATE zima_relation_program
    PUBLIC zima_kernel_api zima_sketcher zima_transition_core zima_cam zima_mechanisms nlohmann_json::nlohmann_json
    PRIVATE OpenSSL::Crypto ZLIB::ZLIB zstd::libzstd zima_simdjson)

add_library(zima_cam modules/cam/src/press_brake.cpp modules/cam/src/program.cpp modules/cam/src/facing.cpp modules/cam/src/profile_milling.cpp modules/cam/src/serialization.cpp)
target_sources(zima_cam PRIVATE modules/cam/src/print_playback.cpp)
target_include_directories(zima_cam PUBLIC modules/cam/include)
target_link_libraries(zima_cam PUBLIC zima_kernel_api nlohmann_json::nlohmann_json PRIVATE zima_sketcher)
add_library(zima_cam_native modules/cam/src/press_brake_geometry.cpp modules/cam/src/native_sweep.cpp modules/cam/src/native_simulation.cpp)
target_link_libraries(zima_cam_native PUBLIC zima_cam PRIVATE TKMesh
    TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKGeomAlgo TKTopAlgo TKPrim TKBO TKBool)

add_library(zima_clipper2 STATIC third_party/clipper2/src/clipper.engine.cpp
    third_party/clipper2/src/clipper.offset.cpp)
target_include_directories(zima_clipper2 SYSTEM PUBLIC third_party/clipper2/include)
add_library(zima_print STATIC modules/cam/src/print_job.cpp modules/cam/src/print_gcode.cpp)
target_link_libraries(zima_print PUBLIC zima_cam PRIVATE zima_kernel_occt zima_clipper2
    TKernel TKMath TKBRep TKMesh TKTopAlgo TKGeomBase TKG3d TKG2d)

add_library(zima_render modules/render/src/renderer.cpp)
find_package(Threads REQUIRED)
target_include_directories(zima_render PUBLIC modules/render/include)
target_link_libraries(zima_render PUBLIC zima_document_core zima_kernel_api PRIVATE Threads::Threads)

add_library(zima_mechanisms modules/mechanisms/src/planar_mechanism.cpp
    modules/mechanisms/src/transmission_mechanism.cpp
    modules/mechanisms/src/hose.cpp
    modules/mechanisms/src/flexibility.cpp)
target_include_directories(zima_mechanisms PUBLIC modules/mechanisms/include)
target_link_libraries(zima_mechanisms PUBLIC zima_kernel_api)

add_library(zima_assembly
    modules/assembly/src/assembly_document.cpp
    modules/assembly/src/exploded_view.cpp
    modules/assembly/src/pitch_transmission_geometry.cpp
    modules/assembly/src/fem_study.cpp
    modules/assembly/src/assembly_mechanisms.cpp
    modules/assembly/src/assembly_sketches.cpp
    modules/assembly/src/assembly_history.cpp
    modules/assembly/src/assembly_session.cpp modules/assembly/src/file_relocation.cpp)
target_include_directories(zima_assembly PUBLIC modules/assembly/include)
set_source_files_properties(modules/assembly/src/assembly_document.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>")
target_link_libraries(zima_assembly
    PUBLIC zima_kernel_api zima_document_core
    PRIVATE nlohmann_json::nlohmann_json)

add_library(zima_assembly_mechanisms modules/assembly/src/planar_motion.cpp
    modules/assembly/src/motion_program.cpp
    modules/assembly/src/machine_motion.cpp
    modules/assembly/src/spatial_motion.cpp)
target_link_libraries(zima_assembly_mechanisms PUBLIC zima_assembly zima_mechanisms PRIVATE zima_kernel_occt)

add_library(zima_drawing modules/drawing/src/file_relocation.cpp modules/drawing/src/drawing_document.cpp modules/drawing/src/model_annotations.cpp
    modules/drawing/src/measurement_dimension.cpp modules/drawing/src/balloon.cpp modules/drawing/src/symbol_contacts.cpp
    modules/drawing/src/drawing_template.cpp modules/drawing/src/drawing_section_trace.cpp
    modules/drawing/src/section_measurements.cpp)
target_include_directories(zima_drawing PUBLIC modules/drawing/include)
target_link_libraries(zima_drawing
    PUBLIC zima_kernel_api zima_document_core
    PRIVATE nlohmann_json::nlohmann_json)

add_library(zima_measurement modules/measurement/src/measurement.cpp)
target_include_directories(zima_measurement PUBLIC modules/measurement/include)
target_link_libraries(zima_measurement PUBLIC zima_kernel_api)

add_library(zima_flow STATIC modules/flow/src/venturi.cpp modules/flow/src/airfoil.cpp
    modules/flow/src/sketch_airfoil.cpp)
target_link_libraries(zima_flow PUBLIC zima_sketcher PRIVATE zima_document_core)
target_include_directories(zima_flow PUBLIC modules/flow/include)

add_library(zima_workspace modules/workspace/src/workspace.cpp
    modules/workspace/src/sheet_transition_operations.cpp
    modules/workspace/src/boundary_surface_operations.cpp
    modules/workspace/src/surface_sewing_operations.cpp
    modules/workspace/src/surface_thicken_operations.cpp
    modules/workspace/src/part_block.cpp
    modules/workspace/src/sheet_form_operations.cpp
    modules/workspace/src/surface_intersection_operations.cpp
    modules/workspace/src/surface_trim_operations.cpp
    modules/workspace/src/general_surface_operations.cpp
    modules/workspace/src/loft_operations.cpp
    modules/workspace/src/document_copy.cpp
    modules/workspace/src/catalogue_copy.cpp
    modules/workspace/src/local_component_copy.cpp
    modules/workspace/src/document_operations.cpp
    modules/workspace/src/save_properties.cpp
    modules/workspace/src/file_removal_operations.cpp
    modules/workspace/src/file_rename_operations.cpp
    modules/workspace/src/sketch_truss.cpp
    modules/workspace/src/sketch_truss_sources.cpp
    modules/workspace/src/frame_layout.cpp
    modules/workspace/src/body_operations.cpp
    modules/workspace/src/calculated_body_source.cpp
    modules/workspace/src/cam_operations.cpp
    modules/workspace/src/cam_calculation.cpp
    modules/workspace/src/render_operations.cpp
    modules/workspace/src/fem_operations.cpp
    modules/workspace/src/assembly_fem_operations.cpp
    modules/workspace/src/assembly_fem_sources.cpp
    modules/workspace/src/fem_condition_operations.cpp
    modules/workspace/src/body_reference_operations.cpp modules/workspace/src/construction_reference_operations.cpp
    modules/workspace/src/history_operations.cpp
    modules/workspace/src/history_deletion.cpp
    modules/workspace/src/assembly_history_operations.cpp
    modules/workspace/src/construction_removal.cpp
    modules/workspace/src/reference_sources.cpp
    modules/workspace/src/context_reference_sources.cpp
    modules/workspace/src/part_transactions.cpp
    modules/workspace/src/linked_sketch_profiles.cpp
    modules/workspace/src/document_dependencies.cpp
    modules/workspace/src/export_operations.cpp
    modules/workspace/src/import_operations.cpp
    modules/workspace/src/imported_feature_operations.cpp
    modules/workspace/src/assembly_import_operations.cpp
    modules/workspace/src/named_view_operations.cpp
    modules/workspace/src/metadata_operations.cpp
    modules/workspace/src/engineering_metadata_operations.cpp
    modules/workspace/src/relation_operations.cpp
    modules/workspace/src/component_regeneration.cpp
    modules/workspace/src/stock_measurements.cpp
    modules/workspace/src/family_operations.cpp
    modules/workspace/src/component_properties.cpp
    modules/workspace/src/component_removal.cpp
    modules/workspace/src/component_operations.cpp
    modules/workspace/src/component_source_operations.cpp
    modules/workspace/src/drawing_operations.cpp
    modules/workspace/src/drawing_state.cpp
    modules/workspace/src/drawing_sources.cpp
    modules/workspace/src/drawing_annotation_sources.cpp
    modules/workspace/src/drawing_title_operations.cpp
    modules/workspace/src/drawing_dimension_operations.cpp modules/workspace/src/drawing_balloon_operations.cpp
    modules/workspace/src/drawing_annotation_operations.cpp
    modules/workspace/src/model_dimension_layout_operations.cpp
    modules/workspace/src/drawing_label_operations.cpp
    modules/workspace/src/drawing_view_operations.cpp
    modules/workspace/src/drawing_projection.cpp
    modules/workspace/src/drawing_hatch_operations.cpp
    modules/workspace/src/sketch_properties.cpp
    modules/workspace/src/sketch_operations.cpp
    modules/workspace/src/sketch_reference_operations.cpp
    modules/workspace/src/sketch_intersection_operations.cpp
    modules/workspace/src/sketch_curve_intersection_operations.cpp
    modules/workspace/src/native_documents.cpp
    modules/workspace/src/legacy_fasteners.cpp
    modules/workspace/src/part_references.cpp
    modules/workspace/src/assembly_collisions.cpp
    modules/workspace/src/assembly_weld.cpp
    modules/workspace/src/model_calculation.cpp
    modules/workspace/src/modeling_confirmation.cpp
    modules/workspace/src/flexibility_operations.cpp
    modules/workspace/src/mechanism_part_sources.cpp
    modules/workspace/src/placement_edit.cpp
    modules/workspace/src/external_placement_references.cpp
    modules/workspace/src/placement_reference_removal.cpp
    modules/workspace/src/feature_reference_input.cpp
    modules/workspace/src/drill_reference_operations.cpp
    modules/workspace/src/profile_reference_operations.cpp
    modules/workspace/src/primitive_reference_operations.cpp
    modules/workspace/src/primitive_operations.cpp
    modules/workspace/src/measurement_edits.cpp
    modules/workspace/src/body_properties_edits.cpp
    modules/workspace/src/tolerance_analysis.cpp modules/workspace/src/measurement_operations.cpp
    modules/workspace/src/section_operations.cpp
    modules/workspace/src/section_reference_operations.cpp
    modules/workspace/src/appearance_operations.cpp
    modules/workspace/src/source_appearance_operations.cpp
    modules/workspace/src/hole_operations.cpp
    modules/workspace/src/opening_operations.cpp
    modules/workspace/src/holes_operations.cpp
    modules/workspace/src/bend_operations.cpp
    modules/workspace/src/press_brake_profile.cpp
    modules/workspace/src/sheet_profile_operations.cpp
    modules/workspace/src/sheet_transform_operations.cpp
    modules/workspace/src/mech_keyway_operations.cpp
    modules/workspace/src/mech_spline_operations.cpp
    modules/workspace/src/mech_gear_operations.cpp
    modules/workspace/src/mech_groove_operations.cpp
    modules/workspace/src/mech_v_pulley_operations.cpp
    modules/workspace/src/sheet_state_operations.cpp
    modules/workspace/src/solid_state_operations.cpp
    modules/workspace/src/sheet_exchange_operations.cpp
    modules/workspace/src/line_bend_operations.cpp
    modules/workspace/src/sheet_body_conversion.cpp
    modules/workspace/src/flat_operations.cpp
    modules/workspace/src/opening_component_operations.cpp
    modules/workspace/src/template_operations.cpp modules/workspace/src/template_object_operations.cpp
    modules/workspace/src/body_scale_operations.cpp
    modules/workspace/src/body_link_operations.cpp
    modules/workspace/src/inserted_stock.cpp
    modules/workspace/src/screw_flight.cpp
    modules/workspace/src/symbol_operations.cpp
    modules/workspace/src/opening_targets.cpp
    modules/workspace/src/shaft_thread_operations.cpp
    modules/workspace/src/drill_point_operations.cpp
    modules/workspace/src/operation_input.cpp
    modules/workspace/src/value_lock_operations.cpp
    modules/workspace/src/derived_copy_operations.cpp
    modules/workspace/src/derived_copy_edits.cpp
    modules/workspace/src/edge_treatment_operations.cpp
    modules/workspace/src/shell_operations.cpp
    modules/workspace/src/assembly_cut_operations.cpp
    modules/workspace/src/assembly_profile_operations.cpp
    modules/workspace/src/profile_operations.cpp
    modules/workspace/src/profile_targets.cpp
    modules/workspace/src/sweep_point_operations.cpp
    modules/workspace/src/sweep_operations.cpp)
set_source_files_properties(modules/workspace/src/model_calculation.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>")
target_include_directories(zima_workspace PUBLIC modules/workspace/include)
target_link_libraries(zima_workspace PUBLIC
    zima_document_core zima_assembly zima_drawing zima_kernel_occt zima_interchange zima_measurement zima_symbols
    PRIVATE nlohmann_json::nlohmann_json OpenSSL::Crypto ZLIB::ZLIB zima_cam_native TKBRep TKTopAlgo TKBO TKPrim TKGeomBase)

add_library(zima_command_host
    modules/command_host/src/host.cpp
    modules/command_host/src/model_tree.cpp
    modules/command_host/src/primitive_commands.cpp
    modules/command_host/src/assembly_cut_commands.cpp
    modules/command_host/src/profile_commands.cpp
    modules/command_host/src/template_commands.cpp modules/command_host/src/template_object_commands.cpp
    modules/command_host/src/sweep_commands.cpp
    modules/command_host/src/measurement_commands.cpp
    modules/command_host/src/body_properties_commands.cpp
    modules/command_host/src/section_commands.cpp
    modules/command_host/src/appearance_commands.cpp
    modules/command_host/src/hole_commands.cpp
    modules/command_host/src/holes_commands.cpp
    modules/command_host/src/bend_commands.cpp
    modules/command_host/src/solid_state_commands.cpp
    modules/command_host/src/flat_commands.cpp
    modules/command_host/src/opening_commands.cpp
    modules/command_host/src/drill_point_commands.cpp
    modules/command_host/src/shell_commands.cpp
    modules/command_host/src/edge_treatment_queries.cpp
    modules/command_host/src/value_lock_commands.cpp
    modules/command_host/src/derived_copy_queries.cpp
    modules/command_host/src/derived_copy_commands.cpp
    modules/command_host/src/edge_treatment_commands.cpp
    modules/command_host/src/document_commands.cpp
    modules/command_host/src/body_commands.cpp
    modules/command_host/src/history_commands.cpp
    modules/command_host/src/reference_commands.cpp
    modules/command_host/src/construction_commands.cpp
    modules/command_host/src/construction_parameters.cpp
    modules/command_host/src/model_dimension_layout_commands.cpp
    modules/command_host/src/placement_commands.cpp
    modules/command_host/src/sketch_commands.cpp
    modules/command_host/src/sketch_curve_commands.cpp
    modules/command_host/src/sketch_relation_commands.cpp
    modules/command_host/src/sketch_dimension_commands.cpp
    modules/command_host/src/sketch_reference_commands.cpp
    modules/command_host/src/sketch_text_commands.cpp
    modules/command_host/src/sketch_spline_commands.cpp
    modules/command_host/src/import_commands.cpp
    modules/command_host/src/export_commands.cpp
    modules/command_host/src/named_view_commands.cpp
    modules/command_host/src/metadata_commands.cpp
    modules/command_host/src/engineering_metadata_commands.cpp
    modules/command_host/src/component_property_commands.cpp
    modules/command_host/src/component_commands.cpp
    modules/command_host/src/drawing_title_commands.cpp
    modules/command_host/src/drawing_dimension_commands.cpp
    modules/command_host/src/drawing_annotation_commands.cpp
    modules/command_host/src/drawing_balloon_commands.cpp
    modules/command_host/src/drawing_commands.cpp)
target_include_directories(zima_command_host PUBLIC modules/command_host/include)
target_link_libraries(zima_command_host PUBLIC zima_commands zima_workspace)
target_link_libraries(zima_command_host PUBLIC zima_browser_store)
target_sources(zima_command_host PRIVATE modules/command_host/src/browser_commands.cpp)
# Commands carry UTF-8 paths and localized text even without Qt's build flags.
target_compile_options(zima_command_host PUBLIC $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(zima_kernel_occt
    modules/kernel_occt/src/figure_mesh.cpp
    modules/kernel_occt/src/occt_surface_data.cpp
    modules/kernel_occt/src/seam_inspection.cpp
    modules/kernel_occt/src/curve_plane_intersection.cpp
    modules/kernel_occt/src/occt_boundary_intersection_graph.cpp
    modules/kernel_occt/src/occt_boundary_union.cpp
    modules/kernel_occt/src/occt_planar_edge_chamfer.cpp
    modules/kernel_occt/src/occt_planar_edge_fillet.cpp
    modules/kernel_occt/src/occt_variable_fillet.cpp
    modules/kernel_occt/src/ordered_up_to.cpp
    modules/kernel_occt/src/sectioned_normal_offset.cpp
    modules/kernel_occt/src/directional_projection.cpp
    modules/kernel_occt/src/sheet_exchange.cpp
    modules/kernel_occt/src/screw_flight.cpp
    modules/kernel_occt/src/planar_profile.cpp
    modules/kernel_occt/src/step_source_document.cpp
    modules/kernel_occt/src/occt_kernel.cpp
    modules/kernel_occt/src/fem_cylinder.cpp)
# Optional native continuation data belongs to this exact shared modeling code.
# Normalize checkout newlines so Windows/Linux and Git-exported sources agree.
file(GLOB_RECURSE ZIMA_HISTORY_ALGORITHM_SOURCES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_occt/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_occt/src/*.inc"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_occt/src/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_occt/include/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_api/src/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_api/src/*.inc"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/kernel_api/include/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools/dependencies/vcpkg-ports/opencascade/*")
list(APPEND ZIMA_HISTORY_ALGORITHM_SOURCES
    "${CMAKE_CURRENT_SOURCE_DIR}/vcpkg.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/../tools/dependencies/occt-gauss-large-spans.patch"
    "${CMAKE_CURRENT_SOURCE_DIR}/modules/document_core/src/viewer_packet_json.cpp")
list(SORT ZIMA_HISTORY_ALGORITHM_SOURCES)
set(ZIMA_HISTORY_ALGORITHM_SIGNATURE "occt-${ZIMA_OCCT_VERSION}-history-v1")
foreach(ZIMA_HISTORY_ALGORITHM_SOURCE IN LISTS ZIMA_HISTORY_ALGORITHM_SOURCES)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${ZIMA_HISTORY_ALGORITHM_SOURCE}")
    file(READ "${ZIMA_HISTORY_ALGORITHM_SOURCE}" ZIMA_HISTORY_ALGORITHM_CONTENT)
    string(REPLACE "\r\n" "\n" ZIMA_HISTORY_ALGORITHM_CONTENT "${ZIMA_HISTORY_ALGORITHM_CONTENT}")
    file(RELATIVE_PATH ZIMA_HISTORY_ALGORITHM_NAME "${CMAKE_CURRENT_SOURCE_DIR}" "${ZIMA_HISTORY_ALGORITHM_SOURCE}")
    string(SHA256 ZIMA_HISTORY_ALGORITHM_ITEM "${ZIMA_HISTORY_ALGORITHM_CONTENT}")
    string(APPEND ZIMA_HISTORY_ALGORITHM_SIGNATURE "${ZIMA_HISTORY_ALGORITHM_NAME}:${ZIMA_HISTORY_ALGORITHM_ITEM};")
endforeach()
string(SHA256 ZIMA_HISTORY_ALGORITHM_HASH "${ZIMA_HISTORY_ALGORITHM_SIGNATURE}")
configure_file(modules/kernel_occt/src/kernel_history_version.hpp.in
    generated/kernel_history_version.hpp @ONLY)
target_include_directories(zima_kernel_occt PUBLIC
    modules/kernel_occt/include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(zima_kernel_occt
    PUBLIC zima_kernel_api
    PRIVATE TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKGeomAlgo
            TKTopAlgo TKPrim TKBO TKBool TKMesh)
target_link_libraries(zima_assembly PRIVATE zima_kernel_occt)
target_link_libraries(zima_kernel_occt PRIVATE TKOffset)
target_link_libraries(zima_kernel_occt PRIVATE TKFillet)
target_link_libraries(zima_kernel_occt PRIVATE TKFeat)
target_link_libraries(zima_kernel_occt PRIVATE TKShHealing)
set_source_files_properties(modules/kernel_occt/src/occt_kernel.cpp PROPERTIES
    COMPILE_OPTIONS "$<$<CXX_COMPILER_ID:MSVC>:/bigobj>")
target_link_libraries(zima_kernel_occt PRIVATE
    TKDESTEP TKDEIGES TKDESTL TKXSBase TKXCAF TKCAF TKLCAF TKCDF)

add_library(zima_manufacturer_package STATIC app/manufacturer_package.cpp)
target_link_libraries(zima_manufacturer_package PRIVATE Qt6::CorePrivate Qt6::Network)

add_library(zima_viewer
    modules/viewer/src/mesh_view.cpp
    modules/viewer/src/measurement.cpp
    modules/viewer/src/rigid_scene.cpp
    modules/viewer/src/rigid_scene_gpu.cpp
    modules/viewer/src/picking.cpp)
target_include_directories(zima_viewer PUBLIC modules/viewer/include)
target_link_libraries(zima_viewer PUBLIC zima_kernel_api zima_measurement zima_document_core
    Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Svg)

add_library(zima_assembly_motion_view modules/assembly/src/planar_motion_scene.cpp
    modules/assembly/src/planar_motion_input.cpp modules/assembly/src/spatial_motion_input.cpp
    modules/assembly/src/flexibility_motion_input.cpp)
target_link_libraries(zima_assembly_motion_view PUBLIC zima_assembly_mechanisms zima_viewer)

add_library(zima_drawing_render modules/drawing_render/src/template_image_import.cpp modules/drawing_render/src/sheet_renderer.cpp modules/drawing_render/src/pdf_export.cpp modules/drawing_render/src/dxf_export.cpp modules/drawing_render/src/image_export.cpp)
target_include_directories(zima_drawing_render PUBLIC modules/drawing_render/include modules/viewer/include PRIVATE app)
target_link_libraries(zima_drawing_render PUBLIC zima_drawing zima_workspace Qt6::Gui Qt6::Svg Qt6::OpenGL)
target_link_libraries(zima_command_host PUBLIC zima_drawing_render)

add_library(zima_ui modules/ui/src/properties_subwindow.cpp
    modules/ui/src/operation_activity.cpp
    modules/ui/src/reference_cell.cpp
    modules/ui/src/container_placement_section.cpp)
target_include_directories(zima_ui PUBLIC modules/ui/include)
target_link_libraries(zima_ui PUBLIC Qt6::Widgets zima_document_core)
if(ZIMA_BUILD_TESTS)
    add_executable(zima_browser_ui_tests tests/browser_ui_tests.cpp
        browser/browser.cpp browser/browser.hpp browser/credentials.cpp browser/credentials.hpp
        app/file_dialog.cpp app/resource_icon.cpp app/application_settings.cpp app/zima_resources.qrc)
    set_target_properties(zima_browser_ui_tests PROPERTIES AUTOMOC ON AUTORCC ON)
    target_link_libraries(zima_browser_ui_tests PRIVATE zima_browser_store zima_ui zima_pdf_preview
        qt6keychain Qt6::WebEngineWidgets Qt6::WebChannel Qt6::Svg Qt6::Quick Qt6::OpenGLWidgets)
    target_compile_options(zima_browser_ui_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_browser_ui COMMAND zima_browser_ui_tests)
    add_executable(zima_browser_bookmark_menu_tests tests/browser_bookmark_menu_tests.cpp
        browser/browser.cpp browser/browser.hpp browser/credentials.cpp browser/credentials.hpp
        app/file_dialog.cpp app/resource_icon.cpp app/application_settings.cpp app/zima_resources.qrc)
    set_target_properties(zima_browser_bookmark_menu_tests PROPERTIES AUTOMOC ON AUTORCC ON)
    target_link_libraries(zima_browser_bookmark_menu_tests PRIVATE zima_browser_store zima_ui
        qt6keychain Qt6::WebEngineWidgets Qt6::WebChannel Qt6::Svg Qt6::Quick Qt6::OpenGLWidgets)
    target_compile_options(zima_browser_bookmark_menu_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_browser_bookmark_menu_tests COMMAND zima_browser_bookmark_menu_tests)
    add_executable(zima_file_manager_ui_tests tests/file_manager_ui_tests.cpp
        app/file_manager_tab.cpp app/manufacturer_catalogue.cpp app/manufacturer_catalogue_dialog.cpp
        app/file_dialog.cpp app/resource_icon.cpp
        app/application_settings.cpp app/zima_resources.qrc)
    set_target_properties(zima_file_manager_ui_tests PROPERTIES AUTOMOC ON AUTORCC ON)
    target_include_directories(zima_file_manager_ui_tests PRIVATE app)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    target_link_libraries(zima_file_manager_ui_tests PRIVATE zima_ui zima_relation_program zima_manufacturer_package Qt6::Network OpenSSL::Crypto Qt6::Widgets Qt6::Svg Qt6::WebEngineWidgets Qt6::Test)
    target_compile_options(zima_file_manager_ui_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_file_manager_ui COMMAND zima_file_manager_ui_tests)
    add_test(NAME zima_directory_scripts_ui COMMAND zima_file_manager_ui_tests --directory-scripts)
    add_test(NAME zima_figure_library_ui COMMAND zima_file_manager_ui_tests --figure-library)
    add_test(NAME zima_component_file_picker_ui COMMAND zima_file_manager_ui_tests --component-picker)
    add_test(NAME zima_file_manager_directory_prototypes_ui COMMAND zima_file_manager_ui_tests --directory-prototypes)
    add_test(NAME zima_work_examples_file_manager_ui COMMAND zima_file_manager_ui_tests --work-examples)
    set_tests_properties(zima_work_examples_file_manager_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_file_manager_controls_ui COMMAND zima_file_manager_ui_tests --file-controls)
    add_test(NAME zima_file_manager_loading_ui COMMAND zima_file_manager_ui_tests --directory-loading)
    set_tests_properties(zima_file_manager_loading_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 30)
    add_test(NAME zima_file_manager_metadata_protection_ui COMMAND zima_file_manager_ui_tests --metadata-protection)
    set_tests_properties(zima_file_manager_metadata_protection_ui PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_file_manager_controls_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 60)
    add_test(NAME zima_file_manager_background_operations_ui COMMAND zima_file_manager_ui_tests --file-operations)
    set_tests_properties(zima_file_manager_background_operations_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 180)
    add_test(NAME zima_file_manager_portable_sources_ui COMMAND zima_file_manager_ui_tests --portable-factory-sources)
    add_test(NAME zima_file_manager_source_branding_ui COMMAND zima_file_manager_ui_tests --source-branding)
    add_test(NAME zima_factory_stock_material_ui COMMAND zima_file_manager_ui_tests --factory-stock-materials)
    set_tests_properties(zima_factory_stock_material_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=$<IF:$<BOOL:${WIN32}>,windows,offscreen>;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --disable-gpu-compositing --no-sandbox" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME zima_file_manager_catalogue_ui COMMAND zima_file_manager_ui_tests --catalogue)
    set_tests_properties(zima_file_manager_catalogue_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_file_manager_websites_ui COMMAND zima_file_manager_ui_tests --manufacturer-websites)
    set_tests_properties(zima_file_manager_websites_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox" WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_file_manager_ui zima_directory_scripts_ui zima_figure_library_ui zima_file_manager_portable_sources_ui zima_file_manager_source_branding_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --no-sandbox")
    set_tests_properties(zima_file_manager_ui zima_directory_scripts_ui zima_figure_library_ui zima_file_manager_source_branding_ui PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")
endif()

add_subdirectory(modules/interchange/proe_neutral)
add_library(zima_interchange modules/interchange/src/interchange.cpp
    modules/interchange/src/dxf.cpp
    modules/interchange/src/dxf_export.cpp modules/interchange/src/planar_face.cpp
    modules/interchange/src/step.cpp modules/interchange/src/step_model.cpp
    modules/interchange/src/model_import.cpp modules/interchange/src/neu.cpp
    modules/interchange/src/external_step.cpp
    modules/interchange/src/solidworks.cpp
    modules/interchange/src/prism_recovery.cpp
    modules/interchange/src/blender_scene.cpp
    modules/interchange/src/neutral_history.cpp
    modules/interchange/src/history_recovery.cpp
    modules/interchange/src/freecad_history.cpp
    modules/interchange/src/freecad.cpp)
set(blender_bridge "${CMAKE_CURRENT_SOURCE_DIR}/../tools/blender-nurbs-step.py")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${blender_bridge}")
file(READ "${blender_bridge}" blender_source)
configure_file(modules/interchange/src/blender_script.hpp.in generated/blender_script.hpp @ONLY)
target_include_directories(zima_interchange PUBLIC modules/interchange/include PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_options(zima_interchange PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
target_link_libraries(zima_interchange PUBLIC zima_sketcher zima_document_core zima_assembly zima_kernel_occt
    PRIVATE zima_proe_neutral Qt6::CorePrivate ZLIB::ZLIB TKDESTEP TKXSBase TKXCAF TKCAF TKLCAF TKCDF TKBRep TKGeomBase TKShHealing)

include(app/workspace/sources.cmake)

add_library(zima_edge_treatment_preview
    app/workspace/edge_preview_helpers.cpp)
target_link_libraries(zima_edge_treatment_preview PUBLIC
    zima_document_core zima_kernel_api)
target_compile_options(zima_edge_treatment_preview PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(zima_dxf_preview STATIC
    third_party/qdxf/src/dxfinterface.cpp third_party/qdxf/src/dxfsceneview.cpp
    third_party/qdxf/src/mtexttohtml.cpp
    third_party/qdxf/src/dxfsceneview.h
    third_party/qdxf/libdxfrw/src/libdxfrw.cpp
    third_party/qdxf/libdxfrw/src/drw_entities.cpp
    third_party/qdxf/libdxfrw/src/drw_objects.cpp
    third_party/qdxf/libdxfrw/src/intern/drw_textcodec.cpp
    third_party/qdxf/libdxfrw/src/intern/dxfreader.cpp
    third_party/qdxf/libdxfrw/src/intern/dxfwriter.cpp)
set_target_properties(zima_dxf_preview PROPERTIES AUTOMOC ON)
target_include_directories(zima_dxf_preview PUBLIC third_party/qdxf/src)
target_link_libraries(zima_dxf_preview PUBLIC Qt6::Widgets zima_sketcher)
target_compile_options(zima_dxf_preview PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

if(ZIMA_BUILD_TESTS)
    add_executable(zima_model_preview_ui_tests tests/model_preview_ui_tests.cpp
        app/model_preview_tab.cpp app/resource_icon.cpp app/zima_resources.qrc)
    target_include_directories(zima_model_preview_ui_tests PRIVATE app)
    target_link_libraries(zima_model_preview_ui_tests PRIVATE zima_document_core zima_dxf_preview zima_viewer zima_interchange zima_kernel_occt Qt6::Svg)
    target_compile_options(zima_model_preview_ui_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    set_target_properties(zima_model_preview_ui_tests PROPERTIES AUTORCC ON)
    add_test(NAME zima_model_preview_ui COMMAND zima_model_preview_ui_tests)
    set_tests_properties(zima_model_preview_ui PROPERTIES ENVIRONMENT "QT_STYLE_OVERRIDE=Fusion")
    if(WIN32)
        set_tests_properties(zima_model_preview_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=Fusion")
    endif()
endif()

add_library(zima_controller STATIC app/controller_input.cpp app/controller_hid.cpp app/controller_serial.cpp)
target_include_directories(zima_controller PUBLIC app)
target_link_libraries(zima_controller PUBLIC Qt6::Core PRIVATE Threads::Threads)
if(WIN32)
    target_link_libraries(zima_controller PRIVATE hid user32)
endif()
if(ZIMA_BUILD_TESTS)
    add_executable(zima_cpp_controller_input_tests tests/controller_input_tests.cpp)
    target_link_libraries(zima_cpp_controller_input_tests PRIVATE zima_controller)
    add_test(NAME zima_cpp_controller_input_tests COMMAND zima_cpp_controller_input_tests)
endif()

# Optional authoring tool for a single Blender NURBS surface.
add_executable(zima-blender-nurbs EXCLUDE_FROM_ALL tools/blender_nurbs.cpp)
target_link_libraries(zima-blender-nurbs PRIVATE Qt6::Core nlohmann_json::nlohmann_json
    TKernel TKMath TKG3d TKGeomBase TKBRep TKGeomAlgo TKTopAlgo TKOffset TKXSBase TKDESTEP)
target_compile_options(zima-blender-nurbs PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(zima_figures STATIC modules/interchange/src/figure.cpp app/figures/figure_tab.cpp)
target_include_directories(zima_figures PUBLIC modules/interchange/include app)
target_link_libraries(zima_figures PUBLIC Qt6::Widgets Qt6::OpenGLWidgets Qt6::OpenGL)
target_compile_options(zima_figures PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_library(zima_pdf_preview STATIC app/pdf_preview_tab.cpp app/pdf_preview_tab.hpp)
set_target_properties(zima_pdf_preview PROPERTIES AUTOMOC ON)
target_include_directories(zima_pdf_preview PUBLIC app)
target_link_libraries(zima_pdf_preview PUBLIC Qt6::Pdf Qt6::PdfWidgets Qt6::PrintSupport PRIVATE zima_ui)
target_compile_options(zima_pdf_preview PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
if(ZIMA_BUILD_TESTS)
    add_executable(zima_pdf_preview_tests tests/pdf_preview_tests.cpp
        app/resource_icon.cpp app/application_settings.cpp app/zima_resources.qrc)
    set_target_properties(zima_pdf_preview_tests PROPERTIES AUTOMOC ON AUTORCC ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/pdf-runtime")
    target_link_libraries(zima_pdf_preview_tests PRIVATE zima_pdf_preview zima_ui Qt6::Svg Qt6::Test)
    target_compile_options(zima_pdf_preview_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_pdf_preview COMMAND zima_pdf_preview_tests)
    set_tests_properties(zima_pdf_preview PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 120)
endif()

# The fitted wing grid and Gmsh volume meshes share one static solver.
add_library(zima_fem_statics STATIC app/fem_linear_statics.cpp)
target_link_libraries(zima_fem_statics PUBLIC zima_document_core zima_assembly)
add_library(zima_airfoil_mesh STATIC app/airfoil_mesh.cpp)
target_link_libraries(zima_airfoil_mesh PUBLIC zima_flow zima_fem_statics)
add_library(zima_wind_tunnel STATIC modules/flow/src/wind_tunnel.cpp modules/flow/src/volume_flow.cpp)
target_include_directories(zima_wind_tunnel PUBLIC modules/flow/include)
target_link_libraries(zima_wind_tunnel PUBLIC zima_kernel_api PRIVATE zima_flow zima_kernel_occt
    TKernel TKMath TKG3d TKBRep TKTopAlgo TKPrim TKBO TKDESTEP TKXSBase)
add_library(zima_flow_ui STATIC app/venturi_dialog.cpp app/airfoil_dialog.cpp app/airfoil_fem.cpp)
target_link_libraries(zima_flow_ui PRIVATE zima_wind_tunnel zima_airfoil_mesh zima_kernel_occt zima_workspace zima_viewer zima_ui zima_sketcher Qt6::Widgets)
target_compile_options(zima_flow_ui PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_executable(zima-cad-cpp
    app/figures/verification.cpp
    app/figures/part_figure.cpp
    app/controller_workspace.cpp app/controller_dialog.cpp
    app/fem_body_command.cpp app/fem_assembly_command.cpp app/fem_body_ui_verification.cpp app/fem_assembly_ui_verification.cpp app/fem_video_export.cpp
    app/fem_condition_command.cpp app/wire_fem_workspace.cpp app/frame_layout_dialog.cpp app/component_set_dialog.cpp app/pipe_study.cpp
    app/cam_body_command.cpp app/cam_body_ui_verification.cpp app/press_brake_command.cpp
    app/print_command.cpp app/print_view.cpp app/print_workspace.cpp
    app/render_body_command.cpp app/render_job.cpp app/render_ui_verification.cpp
    app/body_link_ui_verification.cpp app/external_placement_ui_verification.cpp
    app/linked_sketch_ui_verification.cpp
    app/linked_owned_sketch_ui_verification.cpp
    app/rotation_axis_ui_verification.cpp
    app/mech_groove_ui_verification.cpp
    app/mech_v_pulley_ui_verification.cpp
    app/mech_gear_ui_verification.cpp
    app/assembly_modes_ui_verification.cpp
    app/mechanism_motion_controller.cpp
    app/motion_program_dialog.cpp
    app/mechanism_definition_dialog.cpp
    app/flexibility_definition_dialog.cpp
    app/flexibility_definition_command.cpp
    app/flexibility_motion_controller.cpp
    app/flexibility_ui_verification.cpp
    app/assembly_navigation_ui_verification.cpp
    app/pattern_exclusion_ui_verification.cpp
    app/planar_pattern_ui_verification.cpp
    app/gui_verification.cpp
    app/application_tools_ui_verification.cpp
    app/sheet_state_ui_verification.cpp
    app/bend_side_ui_verification.cpp
    app/sweep_sketch_frame_ui_verification.cpp
    ${ZIMA_WORKSPACE_SOURCES}
    app/command_console.cpp app/console_ui_verification.cpp app/holes_ui_verification.cpp app/edge_treatment_ui_verification.cpp app/rotation_handle_ui_verification.cpp
    app/main_workspace.cpp app/appearance_dialog.cpp app/appearance_command.cpp app/section_command.cpp app/section_ui_verification.cpp app/assembly_workspace_window.cpp app/template_command.cpp app/symbol_command.cpp app/assembly_collision_command.cpp app/assembly_weld_command.cpp app/numeric_value_lock_command.cpp app/shaft_thread_command.cpp app/derived_copy_command.cpp app/body_scale_command.cpp app/body_scale_ui_verification.cpp
    app/application_settings.cpp app/global_settings_dialog.cpp app/backup_page.cpp app/file_manager_tab.cpp app/manufacturer_catalogue.cpp app/manufacturer_catalogue_dialog.cpp
    app/model_preview_tab.cpp app/tolerance_command.cpp app/explosion_command.cpp app/measurement_command.cpp app/measurement_ui_verification.cpp app/mass_properties_command.cpp
    app/document_tools_dialogs.cpp app/updates_ui_verification.cpp app/ai_settings_page.cpp
    app/drawing_window.cpp app/show_erase_dialog.cpp app/file_dialog.cpp app/resource_icon.cpp
    app/zima_resources.qrc
    app/component_properties_dialog.cpp app/primitive_properties_dialog.cpp
    app/construction_properties_dialog.cpp
    app/orientation_dialog.cpp
    app/sketch_properties_dialog.cpp
    app/bending_tools_editor.cpp
    app/import_options_dialog.cpp
    app/export_options_dialog.cpp
    app/sketch_bspline_properties_dialog.cpp
    app/sketch_text_properties_dialog.cpp
    app/sketch_dimension_properties_dialog.cpp)
if(MSVC)
    # The integrated GUI verification and native document value frames consume
    # about 0.8 MiB before entering profile preview. Match the 8 MiB reserve
    # used by the combined native contract; Windows otherwise reserves 1 MiB.
    target_link_options(zima-cad-cpp PRIVATE /STACK:8388608)
endif()

target_include_directories(zima-cad-cpp PRIVATE app)
target_link_libraries(zima-cad-cpp PRIVATE
    zima_figures zima_cam_native zima_print TKBRep
    zima_assembly_motion_view
    zima_controller
    zima_update_ui zima_ai zima_dxf_preview
    zima_edge_treatment_preview
    zima_command_host zima_commands zima_workspace zima_assembly zima_document_core zima_drawing zima_kernel_occt zima_viewer zima_ui
    zima_interchange nlohmann_json::nlohmann_json
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg Qt6::Multimedia zstd::libzstd)
option(ZIMA_ENABLE_FEM_MESHER "Enable the native Gmsh 4.15.2 FEM mesher" OFF)
if(ZIMA_ENABLE_FEM_MESHER)
    find_path(ZIMA_GMSH_INCLUDE_DIR gmsh.h REQUIRED)
    find_library(ZIMA_GMSH_LIBRARY NAMES gmsh gmsh.dll gmsh-4.15 REQUIRED)
    target_compile_definitions(zima_flow_ui PRIVATE ZIMA_ENABLE_FEM_MESHER=1)
    target_sources(zima_flow_ui PRIVATE app/tunnel_air_mesh.cpp)
    target_sources(zima-cad-cpp PRIVATE app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_thermal.cpp app/fem_probe.cpp app/fem_assembly_calculation.cpp)
    target_compile_definitions(zima-cad-cpp PRIVATE ZIMA_ENABLE_FEM_MESHER=1)
    target_include_directories(zima-cad-cpp PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
    target_link_libraries(zima-cad-cpp PRIVATE zima_fem_statics "${ZIMA_GMSH_LIBRARY}" TKTopAlgo)
    if(WIN32)
        find_file(ZIMA_GMSH_RUNTIME gmsh.dll REQUIRED)
        add_custom_command(TARGET zima-cad-cpp POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different
                "${ZIMA_GMSH_RUNTIME}" "$<TARGET_FILE_DIR:zima-cad-cpp>"
            VERBATIM)
    endif()
endif()
set_target_properties(zima-cad-cpp PROPERTIES AUTORCC ON)
if(WIN32 AND TARGET Qt6::QFFmpegMediaPlugin)
    add_custom_command(TARGET zima-cad-cpp POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DPLUGIN=$<TARGET_FILE:Qt6::QFFmpegMediaPlugin>"
            "-DPLUGIN_NAME=$<TARGET_FILE_NAME:Qt6::QFFmpegMediaPlugin>"
            "-DPLUGIN_GROUP=multimedia"
            "-DQT_RUNTIME_DIRECTORY=$<TARGET_FILE_DIR:Qt6::Core>"
            "-DOUTPUT_DIRECTORY=$<TARGET_FILE_DIR:zima-cad-cpp>"
            -P "${CMAKE_SOURCE_DIR}/../tools/deploy-qt-image-plugin.cmake")
endif()
target_sources(zima-cad-cpp PRIVATE app/workspace/browser.cpp browser/browser.cpp browser/browser.hpp
    browser/credentials.cpp browser/credentials.hpp)
target_link_libraries(zima-cad-cpp PRIVATE zima_manufacturer_package Qt6::Network OpenSSL::Crypto zima_browser_store qt6keychain Qt6::WebEngineWidgets Qt6::WebChannel Qt6::Quick zima_pdf_preview)
set_target_properties(zima-cad-cpp PROPERTIES AUTOMOC ON)
add_dependencies(zima-cad-cpp zima-cad-update)
if(MSVC)
    # Retain the large-object budget for lambda-heavy UI translation units.
    target_compile_options(zima-cad-cpp PRIVATE /bigobj)
endif()
if(WIN32)
    set_target_properties(zima-cad-cpp PROPERTIES WIN32_EXECUTABLE TRUE)
    add_custom_command(TARGET zima-cad-cpp POST_BUILD
        COMMAND ${CMAKE_COMMAND}
            "-DQT_RUNTIME_DIRECTORY=$<TARGET_FILE_DIR:Qt6::Core>"
            "-DOUTPUT_DIRECTORY=$<TARGET_FILE_DIR:zima-cad-cpp>"
            "-DCONFIGURATION=$<CONFIG>"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/../tools/deploy-qt-webengine.cmake")
    # The GUI can retain millions of small topology and selection records.
    # Windows' segment heap avoids long heap walks when releasing those scenes.
    target_sources(zima-cad-cpp PRIVATE app/windows/zima-cad.rc app/windows/segment-heap.manifest)
    set_source_files_properties(app/windows/zima-cad.rc PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/app/windows/app-icon.ico")
endif()
if(WIN32 AND TARGET Qt6::QWindowsIntegrationPlugin)
    add_custom_command(TARGET zima-cad-cpp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:zima-cad-cpp>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt6::QWindowsIntegrationPlugin>"
            "$<TARGET_FILE_DIR:zima-cad-cpp>/platforms/")
endif()

if(WIN32 AND TARGET Qt6::QModernWindowsStylePlugin)
    add_custom_command(TARGET zima-cad-cpp POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:zima-cad-cpp>/styles"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "$<TARGET_FILE:Qt6::QModernWindowsStylePlugin>"
            "$<TARGET_FILE_DIR:zima-cad-cpp>/styles/")
endif()
add_library(zima_desktop_integration app/desktop_integration.cpp)
target_link_libraries(zima_desktop_integration PUBLIC zima_ui Qt6::Widgets Qt6::Svg)
if(WIN32)
    target_link_libraries(zima_desktop_integration PRIVATE shell32 ole32 propsys)
endif()
target_link_libraries(zima-cad-cpp PRIVATE zima_render zima_drawing_render zima_symbols zima_desktop_integration zima_flow_ui)
install(TARGETS zima-cad-cpp RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# A console-subsystem executable. Qt Gui runs offscreen for shared PDF painting; no Widgets are created.
add_library(zima_mcp STATIC cli/mcp_server.cpp cli/mcp_automation.cpp cli/mcp_geometry.cpp cli/mcp_desktop.cpp)
target_link_libraries(zima-cad-cpp PRIVATE zima_mcp)
target_link_libraries(zima_mcp PUBLIC zima_command_host zima_ai PRIVATE TKBRep TKTopAlgo TKGeomBase TKBO TKMath)
target_compile_options(zima_mcp PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
add_executable(zima-cad-cli cli/main.cpp cli/runner.cpp cli/settings.cpp)
target_link_libraries(zima-cad-cli PRIVATE zima_mcp)
target_link_libraries(zima-cad-cli PRIVATE zima_update_client)
if(WIN32 AND TARGET Qt6::QOffscreenIntegrationPlugin)
    add_custom_command(TARGET zima-cad-cli POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:zima-cad-cli>/platforms"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:Qt6::QOffscreenIntegrationPlugin>" "$<TARGET_FILE_DIR:zima-cad-cli>/platforms/")
endif()
install(TARGETS zima-cad-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(WIN32)
    add_subdirectory(third_party/openswx swx EXCLUDE_FROM_ALL)
    add_dependencies(zima-cad-cpp swx2step)
    add_dependencies(zima-cad-cli swx2step)
    install(TARGETS swx2step RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES third_party/openswx/LICENSE DESTINATION licenses RENAME OpenSWX.txt)
    install(FILES third_party/openswx/pugixml/LICENSE.md DESTINATION licenses RENAME pugixml.txt)
endif()

if(UNIX AND NOT APPLE)
    install(FILES app/linux/zima-cad.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES ../resources/branding/app-icon.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
        RENAME zima-cad.svg)
endif()

add_executable(zima-cad-drawing-harness
    app/bending_tools_editor.cpp
    app/document_tools_dialogs.cpp
    app/main_drawing.cpp app/drawing_window.cpp app/sketch_text_properties_dialog.cpp app/show_erase_dialog.cpp app/file_dialog.cpp app/application_settings.cpp
    tests/drawing_ui_contract.cpp tests/show_erase_ui_contract.cpp tests/measurement_dimension_ui_contract.cpp tests/drawing_balloon_ui_contract.cpp
    app/resource_icon.cpp app/zima_resources.qrc)
if(WIN32 AND TARGET Qt6::QJpegPlugin)
    foreach(image_target zima-cad-cpp zima-cad-drawing-harness zima-cad-cli)
        add_custom_command(TARGET ${image_target} POST_BUILD
            COMMAND ${CMAKE_COMMAND}
                "-DPLUGIN=$<TARGET_FILE:Qt6::QJpegPlugin>"
                "-DPLUGIN_NAME=$<TARGET_FILE_NAME:Qt6::QJpegPlugin>"
                "-DQT_RUNTIME_DIRECTORY=$<TARGET_FILE_DIR:Qt6::Core>"
                "-DOUTPUT_DIRECTORY=$<TARGET_FILE_DIR:${image_target}>"
                -P "${CMAKE_SOURCE_DIR}/../tools/deploy-qt-image-plugin.cmake")
    endforeach()
endif()
target_include_directories(zima-cad-drawing-harness PRIVATE app)
target_link_libraries(zima-cad-drawing-harness PRIVATE zima_viewer zima_drawing_render zima_command_host zima_symbols)
target_link_libraries(zima-cad-drawing-harness PRIVATE
    zima_workspace zima_drawing zima_document_core zima_assembly zima_ui
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Svg)
set_target_properties(zima-cad-drawing-harness PROPERTIES AUTORCC ON)
# Native feature definitions also instantiate in the drawing test harness.
# Match the application object format when MSVC's section limit is exceeded.
target_compile_options(zima-cad-drawing-harness PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)

add_executable(zima_cpp_precision_benchmark tests/precision_benchmark.cpp)
target_link_libraries(zima_cpp_precision_benchmark PRIVATE zima_workspace zima_drawing_render Qt6::Gui)
target_compile_options(zima_cpp_precision_benchmark PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_executable(zima_cpp_sweep_precision_benchmark tests/sweep_precision_benchmark.cpp)
target_link_libraries(zima_cpp_sweep_precision_benchmark PRIVATE
    zima_document_core zima_kernel_occt zima_viewer TKTopAlgo TKGeomAlgo)
target_compile_options(zima_cpp_sweep_precision_benchmark PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)

add_executable(zima_cpp_performance_benchmark
    tests/performance_benchmark.cpp)
target_link_libraries(zima_cpp_performance_benchmark PRIVATE
    zima_workspace zima_assembly zima_document_core zima_kernel_occt zima_viewer
    zima_sketcher TKBO TKBool TKTopAlgo TKShHealing TKBRep)
target_compile_options(zima_cpp_performance_benchmark PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)

add_executable(zima_cpp_assembly_view_benchmark tests/assembly_view_benchmark.cpp)
target_link_libraries(zima_cpp_assembly_view_benchmark PRIVATE
    zima_assembly zima_kernel_occt zima_viewer)

add_executable(zima_cpp_silhouette_view_benchmark tests/silhouette_view_benchmark.cpp)
target_link_libraries(zima_cpp_silhouette_view_benchmark PRIVATE
    zima_document_core zima_assembly zima_kernel_occt zima_viewer)
if(ZIMA_BUILD_TESTS)
    add_test(NAME zima_cpp_end_plane_scene_contract
        COMMAND zima_cpp_silhouette_view_benchmark --end-planes)
    add_test(NAME zima_cpp_silhouette_connectivity_contract
        COMMAND zima_cpp_silhouette_view_benchmark --connectivity)
    add_test(NAME zima_cpp_silhouette_normal_bounds_contract
        COMMAND zima_cpp_silhouette_view_benchmark --normal-bounds)
    set_tests_properties(zima_cpp_silhouette_connectivity_contract PROPERTIES
        ENVIRONMENT "QT_STYLE_OVERRIDE=Fusion" TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(zima_cpp_origin_camera_tests tests/origin_camera_tests.cpp)
    target_link_libraries(zima_cpp_origin_camera_tests PRIVATE zima_document_core zima_viewer)
    add_test(NAME zima_cpp_origin_camera_tests COMMAND zima_cpp_origin_camera_tests)
    add_executable(zima_cpp_controller_camera_tests tests/controller_camera_tests.cpp)
    target_link_libraries(zima_cpp_controller_camera_tests PRIVATE zima_viewer)
    add_test(NAME zima_cpp_controller_camera_tests COMMAND zima_cpp_controller_camera_tests)
    set_tests_properties(zima_cpp_controller_camera_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
endif()

add_executable(zima_cpp_history_fingerprint_benchmark tests/history_fingerprint_benchmark.cpp)
target_link_libraries(zima_cpp_history_fingerprint_benchmark PRIVATE zima_kernel_api)

add_executable(zima_cpp_source_refresh_benchmark tests/source_refresh_benchmark.cpp)
target_link_libraries(zima_cpp_source_refresh_benchmark PRIVATE zima_workspace zima_kernel_occt Qt6::Core)

if(ZIMA_BUILD_TESTS)
    add_test(NAME zima_cpp_history_fingerprint_contract COMMAND zima_cpp_history_fingerprint_benchmark)
    add_executable(zima_cpp_solid_straightening_contract_tests tests/solid_straightening_contract_tests.cpp)
    target_link_libraries(zima_cpp_solid_straightening_contract_tests PRIVATE zima_kernel_occt zima_document_core TKGeomAlgo)
    add_test(NAME zima_cpp_solid_straightening_contract_tests COMMAND zima_cpp_solid_straightening_contract_tests)
    add_executable(zima_cpp_solid_state_history_tests tests/solid_state_history_tests.cpp)
    target_link_libraries(zima_cpp_solid_state_history_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_solid_state_history_tests COMMAND zima_cpp_solid_state_history_tests)
    add_executable(zima_cpp_solid_state_kernel_tests tests/solid_state_kernel_tests.cpp)
    target_link_libraries(zima_cpp_solid_state_kernel_tests PRIVATE zima_kernel_occt)
    add_test(NAME zima_cpp_solid_state_kernel_tests COMMAND zima_cpp_solid_state_kernel_tests)
    add_executable(zima_cpp_solid_state_transfer_probe tests/solid_state_transfer_probe.cpp)
    target_link_libraries(zima_cpp_solid_state_transfer_probe PRIVATE zima_document_core zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_solid_state_transfer_probe COMMAND zima_cpp_solid_state_transfer_probe)
    add_executable(zima_cpp_solid_state_face_transfer_document_tests tests/solid_state_face_transfer_document_tests.cpp)
    target_link_libraries(zima_cpp_solid_state_face_transfer_document_tests PRIVATE zima_workspace zima_kernel_occt TKTopAlgo)
    target_link_options(zima_cpp_solid_state_face_transfer_document_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_solid_state_face_transfer_document_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests)
    add_test(NAME zima_cpp_solid_state_twist_attachment_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --twist-attachment)
    add_test(NAME zima_cpp_solid_state_twist_cut_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --twist-cut)
    add_test(NAME zima_cpp_solid_state_formed_chain_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --formed-chains)
    add_test(NAME zima_cpp_solid_state_formed_point_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --formed-points)
    add_test(NAME zima_cpp_solid_state_formed_point_chain_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --formed-point-chains)
    add_test(NAME zima_cpp_solid_state_curved_continuation_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --curved-continuation)
    add_test(NAME zima_cpp_solid_state_sweep_continuation_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --sweep-continuation)
    add_test(NAME zima_cpp_solid_state_helical_continuation_tests COMMAND zima_cpp_solid_state_face_transfer_document_tests --helical-continuation)
    add_executable(zima_cpp_solid_state_document_tests tests/solid_state_document_tests.cpp)
    target_link_options(zima_cpp_solid_state_document_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    target_link_libraries(zima_cpp_solid_state_document_tests PRIVATE zima_command_host zima_workspace zima_kernel_occt TKBO TKTopAlgo)
    add_test(NAME zima_cpp_solid_state_document_tests COMMAND zima_cpp_solid_state_document_tests)
    add_test(NAME zima_cpp_solid_state_attached_restore_tests COMMAND zima_cpp_solid_state_document_tests --restore-attached-prefix)
    add_test(NAME zima_cpp_solid_state_owned_reference_tests COMMAND zima_cpp_solid_state_document_tests --state-owned-reference)
    add_test(NAME zima_cpp_solid_state_spline_document_tests COMMAND zima_cpp_solid_state_document_tests --spline)
    add_test(NAME zima_cpp_solid_state_spatial_sweep_document_tests COMMAND zima_cpp_solid_state_document_tests --spatial-sweeps)
    add_test(NAME zima_cpp_solid_state_fillet_document_tests COMMAND zima_cpp_solid_state_document_tests --fillets)
    add_test(NAME zima_cpp_solid_state_hole_document_tests COMMAND zima_cpp_solid_state_document_tests --holes)
    add_executable(zima_cpp_solid_state_drawing_tests tests/solid_state_drawing_tests.cpp)
    target_link_libraries(zima_cpp_solid_state_drawing_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_solid_state_drawing_tests COMMAND zima_cpp_solid_state_drawing_tests)
    add_test(NAME zima_cpp_solid_state_drawing_chain_tests COMMAND zima_cpp_solid_state_drawing_tests --curved-chain)
    add_executable(zima_cpp_history_reference_view_tests tests/history_reference_view_tests.cpp)
    target_link_libraries(zima_cpp_history_reference_view_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_history_reference_view_tests COMMAND zima_cpp_history_reference_view_tests)
    add_executable(zima_cpp_solid_state_dialog_tests tests/solid_state_dialog_tests.cpp app/application_settings.cpp)
    target_link_libraries(zima_cpp_solid_state_dialog_tests PRIVATE zima_ui zima_document_core Qt6::Widgets)
    target_compile_options(zima_cpp_solid_state_dialog_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_solid_state_dialog_tests COMMAND zima_cpp_solid_state_dialog_tests)
    set_tests_properties(zima_cpp_solid_state_dialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_instance_startup_contract_tests tests/instance_startup_contract_tests.cpp)
    target_include_directories(zima_cpp_instance_startup_contract_tests PRIVATE app)
    target_link_libraries(zima_cpp_instance_startup_contract_tests PRIVATE
        Qt6::Core zima_document_core zima_assembly zima_drawing)
    add_test(NAME zima_cpp_instance_startup_contract
        COMMAND zima_cpp_instance_startup_contract_tests $<TARGET_FILE:zima-cad-cpp>)
    set_tests_properties(zima_cpp_instance_startup_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_remember_working_directory
        COMMAND zima_cpp_instance_startup_contract_tests $<TARGET_FILE:zima-cad-cpp> --remember-working-directory)
    set_tests_properties(zima_cpp_remember_working_directory PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    add_executable(zima_cpp_import_model_contract_tests tests/import_model_contract_tests.cpp)
    target_link_libraries(zima_cpp_import_model_contract_tests PRIVATE zima_interchange zima_workspace TKDEIGES TKPrim Qt6::CorePrivate)
    target_compile_definitions(zima_cpp_import_model_contract_tests PRIVATE ZIMA_IMPORT_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/import")
    add_test(NAME zima_cpp_import_model_contract_tests COMMAND zima_cpp_import_model_contract_tests)
    add_executable(zima_cpp_step_model_contract_tests tests/step_model_contract_tests.cpp)
    target_link_libraries(zima_cpp_step_model_contract_tests PRIVATE zima_interchange zima_kernel_occt TKPrim TKDESTEP TKXCAF TKCAF TKLCAF TKCDF Qt6::Core)
    add_test(NAME zima_cpp_step_model_contract_tests COMMAND zima_cpp_step_model_contract_tests)
    add_test(NAME zima_cpp_extrusion_volume_analytic_contract
        COMMAND zima_cpp_step_model_contract_tests --extrusion-volume-analytic-contract)
    add_test(NAME zima_cpp_extrusion_prefix_cache_contract
        COMMAND zima_cpp_step_model_contract_tests --extrusion-volume-analytic-contract)
    set_tests_properties(zima_cpp_extrusion_volume_analytic_contract PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_EXTRUSION_BY_PARTS=1")
    add_executable(zima_cpp_occt_gauss_interval_contract_tests tests/occt_gauss_interval_contract_tests.cpp)
    target_link_libraries(zima_cpp_occt_gauss_interval_contract_tests PRIVATE zima_kernel_occt TKPrim)
    add_test(NAME zima_cpp_occt_gauss_interval_contract_tests COMMAND zima_cpp_occt_gauss_interval_contract_tests)
    set_tests_properties(zima_cpp_occt_gauss_interval_contract_tests PROPERTIES TIMEOUT 90)
    add_executable(zima_cpp_step_parallel_properties_tests tests/step_parallel_properties_tests.cpp)
    target_link_libraries(zima_cpp_step_parallel_properties_tests PRIVATE zima_interchange zima_kernel_occt TKPrim TKDESTEP)
    add_test(NAME zima_cpp_step_parallel_properties_tests COMMAND zima_cpp_step_parallel_properties_tests)
    add_test(NAME zima_cpp_step_cached_properties_tests COMMAND zima_cpp_step_parallel_properties_tests)
    set_tests_properties(zima_cpp_step_parallel_properties_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_TEST_EXTRUSION_GK_BASELINE=1")
    add_executable(zima_cpp_cam_program_tests tests/cam_program_tests.cpp)
    add_executable(zima_cpp_cam_profile_milling_tests tests/cam_profile_milling_tests.cpp)
    target_link_libraries(zima_cpp_cam_profile_milling_tests PRIVATE zima_cam)
    add_test(NAME zima_cpp_cam_profile_milling_tests COMMAND zima_cpp_cam_profile_milling_tests)
    target_link_libraries(zima_cpp_cam_program_tests PRIVATE zima_cam)
    add_test(NAME zima_cpp_cam_program_tests COMMAND zima_cpp_cam_program_tests)
    add_executable(zima_cpp_print_playback_tests tests/print_playback_tests.cpp)
    target_link_libraries(zima_cpp_print_playback_tests PRIVATE zima_cam)
    add_test(NAME zima_cpp_print_playback_tests COMMAND zima_cpp_print_playback_tests)
    add_executable(zima_cpp_print_job_tests tests/print_job_tests.cpp)
    target_link_libraries(zima_cpp_print_job_tests PRIVATE zima_print zima_workspace
        zima_kernel_occt TKernel TKBRep TKPrim TKBO TKBool TKTopAlgo TKMath)
    add_test(NAME zima_cpp_print_job_tests COMMAND zima_cpp_print_job_tests)
    if(MSVC)
        target_link_options(zima_cpp_print_job_tests PRIVATE /STACK:8388608)
    endif()
    add_executable(zima_cpp_cam_machine_dialog_tests tests/cam_machine_dialog_tests.cpp app/application_settings.cpp)
    add_executable(zima_cpp_cam_editors_tests tests/cam_editors_tests.cpp
        app/resource_icon.cpp app/zima_resources.qrc)
    target_link_libraries(zima_cpp_cam_editors_tests PRIVATE zima_ui zima_cam zima_document_core Qt6::Widgets Qt6::Svg)
    target_compile_options(zima_cpp_cam_editors_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_cam_editors_tests COMMAND zima_cpp_cam_editors_tests)
    set_tests_properties(zima_cpp_cam_editors_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60 RUN_SERIAL TRUE)
    target_link_libraries(zima_cpp_cam_machine_dialog_tests PRIVATE zima_ui zima_cam zima_document_core Qt6::Widgets)
    target_compile_options(zima_cpp_cam_machine_dialog_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_cam_machine_dialog_tests COMMAND zima_cpp_cam_machine_dialog_tests)
    set_tests_properties(zima_cpp_cam_machine_dialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(zima_cpp_cam_document_tests tests/cam_document_tests.cpp)
    target_link_libraries(zima_cpp_cam_document_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_cam_document_tests COMMAND zima_cpp_cam_document_tests)
    add_executable(zima_cpp_cam_sweep_tests tests/cam_sweep_tests.cpp)
    target_link_libraries(zima_cpp_cam_sweep_tests PRIVATE zima_cam_native
        TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKTopAlgo)
    add_test(NAME zima_cpp_cam_sweep_tests COMMAND zima_cpp_cam_sweep_tests)
    add_executable(zima_cpp_cam_simulation_tests tests/cam_simulation_tests.cpp)
    target_link_libraries(zima_cpp_cam_simulation_tests PRIVATE zima_cam_native
        TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKTopAlgo TKPrim)
    add_test(NAME zima_cpp_cam_simulation_tests COMMAND zima_cpp_cam_simulation_tests)
    add_executable(zima_cpp_cam_clamping_tests tests/cam_clamping_tests.cpp)
    target_link_libraries(zima_cpp_cam_clamping_tests PRIVATE zima_cam_native
        TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKTopAlgo TKPrim)
    add_test(NAME zima_cpp_cam_clamping_tests COMMAND zima_cpp_cam_clamping_tests)
    add_executable(zima_cpp_section_contract_tests tests/section_contract_tests.cpp)
    target_link_libraries(zima_cpp_section_contract_tests PRIVATE zima_workspace zima_document_core zima_assembly zima_drawing zima_kernel_occt)
    add_test(NAME zima_cpp_section_contract_tests COMMAND zima_cpp_section_contract_tests)
    add_executable(zima_cpp_section_measurement_tests tests/section_measurement_tests.cpp)
    target_link_libraries(zima_cpp_section_measurement_tests PRIVATE zima_workspace zima_drawing zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_section_measurement_tests COMMAND zima_cpp_section_measurement_tests)
    add_executable(zima_cpp_occt_boundary_intersection_graph_tests
        tests/occt_boundary_intersection_graph_tests.cpp)
    target_link_libraries(zima_cpp_occt_boundary_intersection_graph_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_occt_boundary_intersection_graph_tests
        COMMAND zima_cpp_occt_boundary_intersection_graph_tests)
    add_executable(zima_cpp_occt_boundary_union_tests
        tests/occt_boundary_union_tests.cpp)
    target_link_libraries(zima_cpp_occt_boundary_union_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_occt_boundary_union_tests
        COMMAND zima_cpp_occt_boundary_union_tests)
    add_executable(zima_cpp_direct_batch_edge_treatment_tests
        tests/direct_batch_edge_treatment_tests.cpp)
    target_link_libraries(zima_cpp_direct_batch_edge_treatment_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_direct_batch_edge_treatment_tests
        COMMAND zima_cpp_direct_batch_edge_treatment_tests)
    add_executable(zima_cpp_occt_edge_treatment_support_tests
        tests/occt_edge_treatment_support_tests.cpp)
    target_link_libraries(zima_cpp_occt_edge_treatment_support_tests
        PRIVATE zima_kernel_occt TKPrim TKTopAlgo)
    add_test(NAME zima_cpp_occt_edge_treatment_support_tests
        COMMAND zima_cpp_occt_edge_treatment_support_tests)
    add_executable(zima_cpp_brep_edge_tests tests/brep_edge_tests.cpp)
    target_link_libraries(zima_cpp_brep_edge_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo TKDESTEP)
    add_test(NAME zima_cpp_brep_edge_tests COMMAND zima_cpp_brep_edge_tests)
    add_executable(zima_cpp_occt_planar_edge_fillet_tests
        tests/occt_planar_edge_fillet_tests.cpp)
    target_link_libraries(zima_cpp_occt_planar_edge_fillet_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_occt_planar_edge_fillet_tests
        COMMAND zima_cpp_occt_planar_edge_fillet_tests)
    add_executable(zima_cpp_planar_spline_treatment_tests
        tests/planar_spline_treatment_tests.cpp)
    target_link_libraries(zima_cpp_planar_spline_treatment_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_planar_spline_treatment_tests
        COMMAND zima_cpp_planar_spline_treatment_tests)
    add_executable(zima_cpp_occt_planar_edge_chamfer_tests
        tests/occt_planar_edge_chamfer_tests.cpp)
    target_link_libraries(zima_cpp_occt_planar_edge_chamfer_tests
        PRIVATE zima_kernel_occt TKPrim TKBool TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_occt_planar_edge_chamfer_tests
        COMMAND zima_cpp_occt_planar_edge_chamfer_tests)
    set_tests_properties(zima_cpp_brep_edge_tests
        zima_cpp_occt_planar_edge_fillet_tests
        zima_cpp_occt_planar_edge_chamfer_tests
        zima_cpp_planar_spline_treatment_tests
        PROPERTIES LABELS "mandatory;modeling;topology")
    enable_testing()
    add_test(NAME zima_cpp_symbol_library COMMAND zima_symbol_library_tool
        "${CMAKE_SOURCE_DIR}/../config/symbols/drawing-conventions/ZE-PROJECTION-METHOD.symz"
        "${CMAKE_CURRENT_BINARY_DIR}/projection-symbol-preview.png")
    set_tests_properties(zima_cpp_symbol_library PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_ai_contract_tests tests/ai_contract_tests.cpp app/command_console.cpp
        app/ai_settings_page.cpp app/file_dialog.cpp app/resource_icon.cpp)
    target_include_directories(zima_ai_contract_tests PRIVATE app)
    target_link_libraries(zima_ai_contract_tests PRIVATE zima_mcp zima_ai zima_command_host zima_ui Qt6::Widgets)
    target_compile_options(zima_ai_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_dependencies(zima_ai_contract_tests zima-cad-cli)
    add_test(NAME zima_ai_contract COMMAND zima_ai_contract_tests -platform offscreen)
    set_property(TEST zima_ai_contract PROPERTY ENVIRONMENT "ZIMA_TEST_LIVE_CLI=$<TARGET_FILE:zima-cad-cli>")
    set_tests_properties(zima_ai_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_executable(zima_cpp_cache_storage_contract_tests tests/cache_storage_contract_tests.cpp)
    target_link_libraries(zima_cpp_cache_storage_contract_tests PRIVATE zima_document_core nlohmann_json::nlohmann_json ZLIB::ZLIB zstd::libzstd OpenSSL::Crypto)
    add_test(NAME zima_cpp_cache_storage_contract_tests COMMAND zima_cpp_cache_storage_contract_tests)

    if(WIN32)
        set(ZIMA_GUI_TEST_ENVIRONMENT
            "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=Fusion;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu --disable-gpu-compositing --no-sandbox")
    else()
        set(ZIMA_GUI_TEST_ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    endif()
    set_tests_properties(zima_browser_bookmark_menu_tests PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_component_file_picker_ui PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_executable(zima_cpp_portable_font_contract_tests tests/portable_font_contract_tests.cpp)
    target_link_libraries(zima_cpp_portable_font_contract_tests PRIVATE Qt6::Core Qt6::Gui)
    target_compile_options(zima_cpp_portable_font_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    set_target_properties(zima_cpp_portable_font_contract_tests PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/portable-font/$<CONFIG>/runtime")
    add_custom_command(TARGET zima_cpp_portable_font_contract_tests POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:zima_cpp_portable_font_contract_tests>/config/fonts"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${ZIMA_SKETCH_FONT}" "$<TARGET_FILE_DIR:zima_cpp_portable_font_contract_tests>/config/fonts/osifont-lgpl3fe.ttf"
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:zima_cpp_portable_font_contract_tests>/bin"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:zima_cpp_portable_font_contract_tests>" "$<TARGET_FILE_DIR:zima_cpp_portable_font_contract_tests>/bin/$<TARGET_FILE_NAME:zima_cpp_portable_font_contract_tests>")
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/portable-font/empty")
    add_test(NAME zima_cpp_portable_font_windows_layout COMMAND zima_cpp_portable_font_contract_tests)
    add_test(NAME zima_cpp_portable_font_linux_layout
        COMMAND "$<TARGET_FILE_DIR:zima_cpp_portable_font_contract_tests>/bin/$<TARGET_FILE_NAME:zima_cpp_portable_font_contract_tests>")
    set(ZIMA_FONT_TEST_ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        list(APPEND ZIMA_FONT_TEST_ENVIRONMENT
            "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>")
    endif()
    set_tests_properties(zima_cpp_portable_font_windows_layout zima_cpp_portable_font_linux_layout PROPERTIES
        ENVIRONMENT "${ZIMA_FONT_TEST_ENVIRONMENT}"
        ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:Qt6::Core>"
        WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/portable-font/empty" TIMEOUT 30)
    add_executable(zima_cpp_measurement_contract_tests tests/measurement_contract_tests.cpp)
    add_executable(zima_cpp_face_measurement_demand_tests tests/face_measurement_demand_tests.cpp)
    target_link_libraries(zima_cpp_face_measurement_demand_tests PRIVATE zima_workspace TKBRep TKTopAlgo)
    add_test(NAME zima_cpp_face_measurement_demand_tests COMMAND zima_cpp_face_measurement_demand_tests)
    target_link_libraries(zima_cpp_measurement_contract_tests PRIVATE zima_viewer zima_document_core zima_assembly zima_kernel_occt nlohmann_json::nlohmann_json)
    add_test(NAME zima_cpp_measurement_contract_tests COMMAND zima_cpp_measurement_contract_tests)
    add_test(NAME zima_cpp_measurement_partition_contract_tests COMMAND zima_cpp_measurement_contract_tests --partition-proof)
    add_test(NAME zima_cpp_sweep2d_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sweep_sketch_frame_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=${CMAKE_BINARY_DIR}/sweep-sketch-frame-ui)
    set_tests_properties(zima_cpp_sweep_sketch_frame_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SWEEP_SKETCH_FRAME_ONLY=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    set_tests_properties(zima_cpp_sweep2d_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SWEEP2D_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_helical_sweep_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_helical_sweep_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HELICAL_SWEEP_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_owned_point_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_import_interaction_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/import-interaction)
    set_tests_properties(zima_cpp_import_interaction_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_figure_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=${CMAKE_BINARY_DIR}/figure-ui)
    set_tests_properties(zima_cpp_figure_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FIGURES_ONLY=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_dxf_editor_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=${CMAKE_BINARY_DIR}/dxf-editor-ui)
    set_tests_properties(zima_cpp_dxf_editor_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DXF_ONLY=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_import_face_edit_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=${CMAKE_BINARY_DIR}/import-face-edit-ui)
    set_tests_properties(zima_cpp_import_face_edit_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_FACE_EDIT=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_import_navigation_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/import-navigation)
    set_tests_properties(zima_cpp_import_navigation_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_NAVIGATION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_import_extrusion_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/import-extrusion)
    set_tests_properties(zima_cpp_import_extrusion_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_body_preview_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_invalid_dependent_fillet_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_import_plane_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/import-plane)
    set_tests_properties(zima_cpp_import_plane_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY=1;ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_import_feature_frame_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/import-feature-frame)
    set_tests_properties(zima_cpp_import_feature_frame_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY=1;ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY=1;ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW=1;ZIMA_VERIFY_IMPORT_BODY_FRAME=1;ZIMA_VERIFY_IMPORT_MULTIPLE_REFERENCES=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE
        FIXTURES_SETUP zima_imported_datum_source)
    add_test(NAME zima_cpp_import_empty_feature_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/import-empty-feature)
    set_tests_properties(zima_cpp_import_empty_feature_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY=1;ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY=1;ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW=1;ZIMA_VERIFY_IMPORT_MULTIPLE_REFERENCES=1;ZIMA_VERIFY_IMPORT_EMPTY_FEATURE_OK=1;ZIMA_VERIFY_IMPORTED_BODY_FILE=${CMAKE_SOURCE_DIR}/../Projects/test/import-feature-frame/imported-body-preview.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE
        FIXTURES_REQUIRED zima_imported_datum_source)
    set_tests_properties(zima_cpp_body_preview_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BODY_UI_ONLY=1;ZIMA_VERIFY_BODY_PREVIEW_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_invalid_dependent_fillet_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HISTORY_RECOVERY_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_owned_point_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BODY_CURVE_REFERENCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_owned_sketch_recovery_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_owned_sketch_recovery_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_UNRESOLVED_SWEEP_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_profile_frame_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_profile_opening_limits_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_profile_opening_limits_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PROFILE_OPEN_LIMITS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_profile_on_sheet_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_profile_on_sheet_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PROFILE_ON_SHEET_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_profile_frame_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PROFILE_FRAMES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_return_frame_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_return_frame_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_RETURN_FRAME_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 400 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_origin_pick_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_external_constraints_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_external_constraints_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_CONSTRAINTS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_external_line_segment_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_external_line_segment_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_CONSTRAINTS_ONLY=1;ZIMA_VERIFY_EXTERNAL_LINE_SEGMENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_external_direction_order_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_external_direction_order_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_CONSTRAINTS_ONLY=1;ZIMA_VERIFY_EXTERNAL_DIRECTION_ORDER_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_sketch_origin_pick_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ORIGIN_PICK_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_bend_attachment_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_bend_attachment_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BEND_ATTACHMENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_dimension_edits_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_inline_units_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_inline_units_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DIMENSION_EDITS_ONLY=1;ZIMA_VERIFY_INLINE_UNITS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_dimension_edits_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DIMENSION_EDITS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 300 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_tolerance_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_tolerance_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TOLERANCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_measurement_inspector_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_measurement_inspector_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MEASUREMENT_INSPECTOR_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_executable(zima_cpp_appearance_contract_tests tests/appearance_contract_tests.cpp app/appearance_dialog.cpp)
    target_include_directories(zima_cpp_appearance_contract_tests PRIVATE app)
    target_link_libraries(zima_cpp_appearance_contract_tests PRIVATE zima_document_core zima_assembly zima_ui zima_viewer)
    add_test(NAME zima_cpp_appearance_contract_tests COMMAND zima_cpp_appearance_contract_tests)
    add_test(NAME zima_cpp_surface_texture_contract COMMAND zima_cpp_appearance_contract_tests)
    set_tests_properties(zima_cpp_surface_texture_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TEXTURES_ONLY=1" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_appearance_contract_tests PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}")
    add_test(NAME zima_cpp_command_reference_layer_ui_contract COMMAND zima_cpp_appearance_contract_tests)
    set_tests_properties(zima_cpp_command_reference_layer_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COMMAND_REFERENCE_LAYER_ONLY=1"
        LABELS "viewer_reference" TIMEOUT 120)
    add_test(NAME zima_cpp_scene_annotation_layer_ui_contract COMMAND zima_cpp_appearance_contract_tests)
    set_tests_properties(zima_cpp_scene_annotation_layer_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SCENE_ANNOTATION_LAYER_ONLY=1"
        LABELS "viewer_reference" TIMEOUT 120)
    add_executable(zima_cpp_assembly_annotation_cache_tests tests/assembly_annotation_cache_tests.cpp)
    target_include_directories(zima_cpp_assembly_annotation_cache_tests PRIVATE app)
    target_link_libraries(zima_cpp_assembly_annotation_cache_tests PRIVATE zima_workspace zima_viewer zima_ui)
    add_test(NAME zima_cpp_assembly_annotation_cache_tests COMMAND zima_cpp_assembly_annotation_cache_tests)
    set_tests_properties(zima_cpp_assembly_annotation_cache_tests PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" LABELS "viewer_reference" TIMEOUT 120)
    add_executable(zima_cpp_dimension_identifiers_contract_tests tests/dimension_identifiers_contract_tests.cpp)
    target_link_libraries(zima_cpp_dimension_identifiers_contract_tests PRIVATE zima_workspace zima_document_core zima_assembly zima_drawing zima_kernel_occt)
    add_test(NAME zima_cpp_dimension_identifiers_contract_tests COMMAND zima_cpp_dimension_identifiers_contract_tests)
    add_executable(zima_cpp_history_recovery_contract_tests tests/history_recovery_contract_tests.cpp)
    add_executable(zima_cpp_history_deletion_tests tests/history_deletion_tests.cpp)
    target_link_libraries(zima_cpp_history_deletion_tests PRIVATE zima_workspace TKBRep TKTopAlgo TKPrim TKBO TKShHealing)
    target_link_options(zima_cpp_history_deletion_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_history_deletion_tests COMMAND zima_cpp_history_deletion_tests)
    add_executable(zima_cpp_history_dependency_layer_tests
        tests/history_dependency_layer_tests.cpp)
    target_link_libraries(zima_cpp_history_dependency_layer_tests PRIVATE
        zima_workspace)
    add_test(NAME zima_cpp_history_dependency_layer_tests
        COMMAND zima_cpp_history_dependency_layer_tests)
    target_link_libraries(zima_cpp_history_recovery_contract_tests PRIVATE zima_kernel_occt zima_document_core nlohmann_json::nlohmann_json)
    add_test(NAME zima_cpp_history_recovery_contract_tests COMMAND zima_cpp_history_recovery_contract_tests)
    add_executable(zima_cpp_multibody_contract_tests tests/multibody_contract_tests.cpp)
    target_link_libraries(zima_cpp_multibody_contract_tests PRIVATE zima_document_core zima_kernel_occt TKBRep TKTopAlgo TKG3d TKMath nlohmann_json::nlohmann_json)
    target_link_options(zima_cpp_multibody_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_multibody_contract_tests COMMAND zima_cpp_multibody_contract_tests)
    add_executable(zima_cpp_contract_tests tests/contract_tests.cpp)
    if(MSVC)
        # This combined test keeps ~0.9 MiB of fixtures in main's stack frame.
        # Leave room for OCCT numerical routines, as on Linux's 8 MiB stack.
        target_link_options(zima_cpp_contract_tests PRIVATE /STACK:8388608)
    endif()
    target_link_libraries(zima_cpp_contract_tests PRIVATE
        zima_document_core zima_kernel_occt TKPrim TKDESTEP)
    add_test(NAME zima_cpp_contract_tests COMMAND zima_cpp_contract_tests)
    set_tests_properties(zima_cpp_contract_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_derived_copy_contract_tests tests/derived_copy_contract_tests.cpp)
    target_link_libraries(zima_cpp_derived_copy_contract_tests PRIVATE zima_document_core zima_assembly zima_kernel_occt zima_workspace)
    add_test(NAME zima_cpp_derived_copy_contract_tests COMMAND zima_cpp_derived_copy_contract_tests)
    add_test(NAME zima_cpp_pattern_exclusion_contract COMMAND zima_cpp_derived_copy_contract_tests --exclusions)
    add_executable(zima_cpp_sweep2d_contract_tests tests/sweep2d_contract_tests.cpp)
    target_link_libraries(zima_cpp_sweep2d_contract_tests PRIVATE zima_document_core zima_kernel_occt TKTopAlgo)
    target_link_options(zima_cpp_sweep2d_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_sweep2d_contract_tests COMMAND zima_cpp_sweep2d_contract_tests)
    add_executable(zima_cpp_curve3d_sweep_contract_tests tests/curve3d_sweep_contract_tests.cpp)
    target_link_libraries(zima_cpp_curve3d_sweep_contract_tests PRIVATE zima_document_core zima_kernel_occt nlohmann_json::nlohmann_json)
    target_link_options(zima_cpp_curve3d_sweep_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_curve3d_sweep_contract_tests COMMAND zima_cpp_curve3d_sweep_contract_tests)
    add_executable(zima_cpp_spline_loop_sweep_tests tests/spline_loop_sweep_tests.cpp)
    target_link_libraries(zima_cpp_spline_loop_sweep_tests PRIVATE zima_workspace zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_spline_loop_sweep_tests COMMAND zima_cpp_spline_loop_sweep_tests)
    add_test(NAME zima_cpp_spline_loop_sweep_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/spline-loop-sweep)
    set_tests_properties(zima_cpp_spline_loop_sweep_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SPLINE_LOOP_SWEEP_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_curved_face_point_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/curved-face-points)
    set_tests_properties(zima_cpp_curved_face_point_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_CURVED_FACE_POINT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_executable(zima_cpp_helical_sweep_contract_tests tests/helical_sweep_contract_tests.cpp)
    target_link_libraries(zima_cpp_helical_sweep_contract_tests PRIVATE zima_document_core zima_kernel_occt)
    target_link_options(zima_cpp_helical_sweep_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_helical_sweep_contract_tests COMMAND zima_cpp_helical_sweep_contract_tests)
    add_test(NAME zima_cpp_helical_result_modes_contract COMMAND zima_cpp_helical_sweep_contract_tests --result-modes-only)
    add_test(NAME zima_cpp_helical_base_contour_contract COMMAND zima_cpp_helical_sweep_contract_tests --contours-only)
    set_tests_properties(zima_cpp_helical_base_contour_contract PROPERTIES TIMEOUT 180)
    add_executable(zima_cpp_shaft_thread_contract_tests tests/shaft_thread_contract_tests.cpp)
    target_link_libraries(zima_cpp_shaft_thread_contract_tests PRIVATE zima_document_core zima_kernel_occt)
    target_link_options(zima_cpp_shaft_thread_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_shaft_thread_contract_tests COMMAND zima_cpp_shaft_thread_contract_tests)
    add_executable(zima_cpp_modeled_thread_tests tests/modeled_thread_tests.cpp)
    target_link_libraries(zima_cpp_modeled_thread_tests PRIVATE zima_document_core zima_kernel_occt TKBRep TKTopAlgo)
    target_link_options(zima_cpp_modeled_thread_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_modeled_thread_tests COMMAND zima_cpp_modeled_thread_tests)
    set_tests_properties(zima_cpp_modeled_thread_tests PROPERTIES TIMEOUT 900 RUN_SERIAL TRUE LABELS "mechanics")
    add_executable(zima_cpp_hole_contract_tests tests/hole_contract_tests.cpp)
    target_link_libraries(zima_cpp_hole_contract_tests PRIVATE
        zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_hole_contract_tests
        COMMAND zima_cpp_hole_contract_tests)
    add_executable(zima_cpp_ui_contract_tests
        tests/ui_contract_tests.cpp tests/numeric_value_lock_contract.cpp tests/translation_contract.cpp tests/part_dialog_layout_contract.cpp
        app/primitive_properties_dialog.cpp
        app/construction_properties_dialog.cpp
        app/orientation_dialog.cpp
        app/component_properties_dialog.cpp
        app/file_dialog.cpp app/resource_icon.cpp app/zima_resources.qrc
        app/application_settings.cpp
        app/document_tools_dialogs.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE app/sketch_properties_dialog.cpp app/bending_tools_editor.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE app/show_erase_dialog.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE tests/feature_unit_input_contract.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE tests/mech_keyway_ui_contract.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE tests/bending_tools_ui_contract.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE app/sketch_dimension_properties_dialog.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE app/sketch_bspline_properties_dialog.cpp)
    target_sources(zima_cpp_ui_contract_tests PRIVATE app/sketch_text_properties_dialog.cpp)
    target_include_directories(zima_cpp_ui_contract_tests PRIVATE app)
    target_compile_options(zima_cpp_ui_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
    if(MSVC)
        # The combined dialog/translation fixtures exceed the default Windows stack.
        target_link_options(zima_cpp_ui_contract_tests PRIVATE /STACK:8388608)
    endif()
    target_link_libraries(zima_cpp_ui_contract_tests PRIVATE
        zima_workspace zima_document_core zima_assembly zima_ui zima_viewer
        Qt6::Widgets Qt6::Svg nlohmann_json::nlohmann_json)
    set_target_properties(zima_cpp_ui_contract_tests PROPERTIES AUTORCC ON)
    add_test(NAME zima_cpp_ui_contract_tests COMMAND zima_cpp_ui_contract_tests)
    add_test(NAME zima_cpp_mech_keyway_ui_contract COMMAND zima_cpp_ui_contract_tests)
    add_test(NAME zima_cpp_bending_tools_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_bending_tools_ui_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BENDING_TOOLS_ONLY=1" LABELS "mandatory;sheet-tools" TIMEOUT 120)
    set_tests_properties(zima_cpp_mech_keyway_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "ZIMA_VERIFY_MECH_KEYWAY_ONLY=1")
    set_tests_properties(zima_cpp_ui_contract_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_history_tree_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_history_tree_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "ZIMA_VERIFY_HISTORY_TREE_ONLY=1"
        LABELS "sheet-history;mandatory")
    add_test(NAME zima_cpp_sketch_constraint_buttons_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_sketch_constraint_buttons_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_CONSTRAINT_BUTTONS_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_constraint_hover_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_sketch_constraint_hover_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_CONSTRAINT_HOVER_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_reference_icons_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_sketch_reference_icons_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_REFERENCE_ICONS_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(zima_cpp_file_dialog_contract_tests
        tests/file_dialog_contract_tests.cpp app/file_dialog.cpp
        app/resource_icon.cpp app/zima_resources.qrc)
    target_include_directories(zima_cpp_file_dialog_contract_tests PRIVATE app)
    target_link_libraries(zima_cpp_file_dialog_contract_tests PRIVATE Qt6::Widgets Qt6::Svg)
    set_target_properties(zima_cpp_file_dialog_contract_tests PROPERTIES AUTORCC ON)
    add_test(NAME zima_cpp_file_dialog_contract_tests COMMAND zima_cpp_file_dialog_contract_tests)
    set_tests_properties(zima_cpp_file_dialog_contract_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_tree_branches_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_tree_branches_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TREE_BRANCHES_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_curve_presentation_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_curve_presentation_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CURVE_PRESENTATION_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_origin_display_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_origin_display_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ORIGIN_DISPLAY_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_hole_step_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_hole_step_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HOLE_STEP_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_edge_treatment_fragments_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_edge_treatment_fragments_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EDGE_TREATMENT_FRAGMENTS_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_edge_treatment_method_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_edge_treatment_method_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EDGE_TREATMENT_METHOD_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    add_executable(zima_cpp_operation_activity_tests tests/operation_activity_tests.cpp)
    target_link_libraries(zima_cpp_operation_activity_tests PRIVATE zima_ui zima_workspace)
    add_test(NAME zima_cpp_operation_activity_tests COMMAND zima_cpp_operation_activity_tests)
    set_tests_properties(zima_cpp_operation_activity_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" TIMEOUT 60 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_routing_ports_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory=Projects/test/routing-ports)
    set_tests_properties(zima_cpp_routing_ports_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ROUTING_PORTS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_relations_editor_contract COMMAND zima_cpp_ui_contract_tests)
    add_test(NAME zima_cpp_command_guidance_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_command_guidance_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COMMAND_GUIDANCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 60 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_relations_editor_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_RELATIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 60)
    set_tests_properties(zima_cpp_ui_contract_tests PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}")
    add_test(NAME zima_cpp_entry_tables_contract COMMAND zima_cpp_ui_contract_tests)
    add_test(NAME zima_cpp_sheet_attachment_dialog_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_sheet_attachment_dialog_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_ATTACHMENT_DIALOG_ONLY=1")
    add_test(NAME zima_cpp_sketch_line_styles_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_sketch_line_styles_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_LINE_STYLES_ONLY=1")
    set_tests_properties(zima_cpp_entry_tables_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ENTRY_TABLES_ONLY=1")
    add_test(NAME zima_cpp_part_dialog_layout_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_part_dialog_layout_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PART_DIALOG_LAYOUT_ONLY=1")
    add_test(NAME zima_cpp_point_marker_colors_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_point_marker_colors_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_POINT_MARKERS_ONLY=1")
    add_test(NAME zima_cpp_translations_contract COMMAND zima_cpp_ui_contract_tests)
    add_executable(zima_cpp_source_wire_gpu_tests tests/source_wire_gpu_tests.cpp)
    add_executable(zima_cpp_sketch_midpoint_presentation_tests tests/sketch_midpoint_presentation_tests.cpp)
    target_link_libraries(zima_cpp_sketch_midpoint_presentation_tests PRIVATE zima_viewer zima_sketcher Qt6::Widgets)
    add_test(NAME zima_cpp_sketch_midpoint_presentation_tests COMMAND zima_cpp_sketch_midpoint_presentation_tests)
    set_tests_properties(zima_cpp_sketch_midpoint_presentation_tests PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" TIMEOUT 120 RUN_SERIAL TRUE)
    target_link_libraries(zima_cpp_source_wire_gpu_tests PRIVATE zima_viewer zima_document_core Qt6::Widgets)
    add_test(NAME zima_cpp_source_wire_gpu_tests COMMAND zima_cpp_source_wire_gpu_tests)
    set_tests_properties(zima_cpp_source_wire_gpu_tests PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_rigid_translation_gpu_contract COMMAND zima_cpp_source_wire_gpu_tests --rigid-translation)
    set_tests_properties(zima_cpp_rigid_translation_gpu_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(zima_cpp_unit_input_tests tests/unit_input_tests.cpp)
    target_link_libraries(zima_cpp_unit_input_tests PRIVATE zima_ui)
    add_test(NAME zima_cpp_unit_input_tests COMMAND zima_cpp_unit_input_tests)
    set_tests_properties(zima_cpp_unit_input_tests PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}")
    add_test(NAME zima_cpp_feature_unit_input_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_feature_unit_input_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FEATURE_UNITS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    set_tests_properties(zima_cpp_translations_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TRANSLATIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_face_inspection_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_face_inspection_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_WIRE_ONLY=1")
    add_test(NAME zima_cpp_feature_axis_highlight_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_feature_axis_highlight_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FEATURE_AXIS_HIGHLIGHT_ONLY=1")
    add_test(NAME zima_cpp_sketch_axis_visibility_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_sketch_axis_visibility_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_AXIS_VISIBILITY_ONLY=1")
    add_test(NAME zima_cpp_numeric_value_locks_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_numeric_value_locks_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_VALUE_LOCKS_ONLY=1")
    add_test(NAME zima_cpp_numeric_fields_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_numeric_fields_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_NUMERIC_ONLY=1")
    if(WIN32)
        add_test(NAME zima_cpp_numeric_fields_windows_contract COMMAND zima_cpp_ui_contract_tests)
        set_tests_properties(zima_cpp_numeric_fields_windows_contract PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=windows;ZIMA_VERIFY_NUMERIC_ONLY=1")
        add_test(NAME zima_cpp_numeric_fields_windows11_contract COMMAND zima_cpp_ui_contract_tests)
        set_tests_properties(zima_cpp_numeric_fields_windows11_contract PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=windows11;ZIMA_VERIFY_NUMERIC_ONLY=1")
    endif()
    add_executable(zima_cpp_viewer_contract_tests tests/viewer_contract_tests.cpp)
    add_executable(zima_cpp_route_pick_order_tests tests/route_pick_order_tests.cpp)
    add_executable(zima_cpp_point_station_annotation_tests tests/point_station_annotation_tests.cpp)
    target_link_libraries(zima_cpp_point_station_annotation_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_point_station_annotation_tests COMMAND zima_cpp_point_station_annotation_tests)
    target_link_libraries(zima_cpp_route_pick_order_tests PRIVATE zima_viewer)
    add_test(NAME zima_cpp_route_pick_order_tests COMMAND zima_cpp_route_pick_order_tests)
    set_tests_properties(zima_cpp_route_pick_order_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_curve_placement_contract_tests tests/curve_placement_contract_tests.cpp)
    add_executable(zima_cpp_planar_pattern_route_tests tests/planar_pattern_route_tests.cpp)
    target_link_libraries(zima_cpp_planar_pattern_route_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_planar_pattern_route_tests COMMAND zima_cpp_planar_pattern_route_tests)
    add_executable(zima_cpp_planar_pattern_contract_tests tests/planar_pattern_contract_tests.cpp)
    target_link_libraries(zima_cpp_planar_pattern_contract_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_planar_pattern_contract_tests COMMAND zima_cpp_planar_pattern_contract_tests)
    add_executable(zima_cpp_planar_blend_tests tests/planar_blend_tests.cpp)
    target_link_libraries(zima_cpp_planar_blend_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_planar_blend_tests COMMAND zima_cpp_planar_blend_tests)
    add_executable(zima_cpp_exact_surface_tests tests/exact_surface_tests.cpp)
    target_link_libraries(zima_cpp_exact_surface_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_exact_surface_tests COMMAND zima_cpp_exact_surface_tests)
    add_executable(zima_cpp_exact_surface_capture_tests tests/exact_surface_capture_tests.cpp)
    target_link_libraries(zima_cpp_exact_surface_capture_tests PRIVATE zima_kernel_occt TKTopAlgo nlohmann_json::nlohmann_json)
    add_test(NAME zima_cpp_exact_surface_capture_tests COMMAND zima_cpp_exact_surface_capture_tests)
    add_executable(zima_cpp_exact_surface_placement_tests tests/exact_surface_placement_tests.cpp)
    target_link_libraries(zima_cpp_exact_surface_placement_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_exact_surface_placement_tests COMMAND zima_cpp_exact_surface_placement_tests)
    target_link_libraries(zima_cpp_curve_placement_contract_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_curve_placement_contract_tests COMMAND zima_cpp_curve_placement_contract_tests)
    add_test(NAME zima_cpp_whole_origin_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_save_copy_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_save_copy_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SAVE_COPY_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_retained_feature_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_form_library_path_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_form_library_path_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FORM_LIBRARY_PATH_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    set_tests_properties(zima_cpp_retained_feature_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_RETAINED_FEATURE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_default_origin_nested_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_default_origin_rows_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_default_origin_rows_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PENDING_TREE_ONLY=1;ZIMA_VERIFY_ORIGIN_ROWS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    set_tests_properties(zima_cpp_default_origin_nested_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PENDING_TREE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    set_tests_properties(zima_cpp_whole_origin_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ORIGIN_PERF=synthetic"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    target_link_libraries(zima_cpp_viewer_contract_tests PRIVATE zima_viewer)
    add_test(NAME zima_cpp_viewer_contract_tests COMMAND zima_cpp_viewer_contract_tests)
    add_executable(zima_cpp_planar_mechanism_tests tests/planar_mechanism_tests.cpp)
    target_link_libraries(zima_cpp_planar_mechanism_tests PRIVATE zima_mechanisms)
    add_test(NAME zima_cpp_planar_mechanism_tests COMMAND zima_cpp_planar_mechanism_tests)

    add_executable(zima_cpp_transmission_mechanism_tests tests/transmission_mechanism_tests.cpp)
    target_link_libraries(zima_cpp_transmission_mechanism_tests PRIVATE zima_mechanisms)
    add_test(NAME zima_cpp_transmission_mechanism_tests COMMAND zima_cpp_transmission_mechanism_tests)

    add_executable(zima_cpp_flexibility_tests tests/flexibility_tests.cpp)
    target_link_libraries(zima_cpp_flexibility_tests PRIVATE zima_mechanisms)
    add_test(NAME zima_cpp_flexibility_tests COMMAND zima_cpp_flexibility_tests)

    add_executable(zima_cpp_flexibility_definition_tests tests/flexibility_definition_tests.cpp)
    target_link_libraries(zima_cpp_flexibility_definition_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_flexibility_definition_tests COMMAND zima_cpp_flexibility_definition_tests)

    add_executable(zima_cpp_body_flexibility_tests tests/body_flexibility_tests.cpp)
    target_link_libraries(zima_cpp_body_flexibility_tests PRIVATE zima_assembly_motion_view zima_kernel_occt)
    add_test(NAME zima_cpp_body_flexibility_tests COMMAND zima_cpp_body_flexibility_tests)
    add_test(NAME zima_cpp_hose_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_hose_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FLEXIBILITY_ONLY=1;ZIMA_VERIFY_HOSE_ONLY=1"
        TIMEOUT 150 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_flexibility_command_tests tests/flexibility_command_tests.cpp)
    target_link_libraries(zima_cpp_flexibility_command_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_flexibility_command_tests COMMAND zima_cpp_flexibility_command_tests)

    add_executable(zima_cpp_planar_mechanism_native_tests tests/planar_mechanism_native_tests.cpp)
    target_link_libraries(zima_cpp_planar_mechanism_native_tests PRIVATE zima_mechanisms zima_assembly zima_kernel_occt Qt6::Core)
    add_test(NAME zima_cpp_planar_mechanism_native_tests COMMAND zima_cpp_planar_mechanism_native_tests)

    add_executable(zima_cpp_planar_motion_tests tests/planar_motion_tests.cpp)
    add_executable(zima_cpp_wankel_example_tests tests/wankel_example_tests.cpp)
    target_link_libraries(zima_cpp_wankel_example_tests PRIVATE zima_assembly_motion_view zima_workspace TKTopAlgo)
    add_test(NAME zima_cpp_wankel_example COMMAND zima_cpp_wankel_example_tests
        "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/08-WANKEL")
    add_test(NAME zima_cpp_wankel_geared_example COMMAND zima_cpp_wankel_example_tests
        "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/09-WANKEL-GEARED" --geared)
    add_executable(zima_cpp_spatial_motion_tests tests/spatial_motion_tests.cpp)
    target_link_libraries(zima_cpp_spatial_motion_tests PRIVATE zima_assembly_motion_view zima_kernel_occt)
    add_test(NAME zima_cpp_spatial_motion_tests COMMAND zima_cpp_spatial_motion_tests)
    add_test(NAME zima_cpp_automatic_motion_tests COMMAND zima_cpp_spatial_motion_tests --automatic)
    add_test(NAME zima_cpp_valve_train_example COMMAND zima_cpp_spatial_motion_tests --test-valve
        "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/06-VALVE-TRAIN")
    add_test(NAME zima_cpp_spatial_pose_tests COMMAND zima_cpp_spatial_motion_tests --pose)
    add_test(NAME zima_cpp_spherical_four_bar_tests COMMAND zima_cpp_spatial_motion_tests --spherical
        "${CMAKE_SOURCE_DIR}/../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz")
    target_link_libraries(zima_cpp_planar_motion_tests PRIVATE zima_assembly_motion_view zima_kernel_occt Qt6::Core)
    add_test(NAME zima_cpp_planar_motion_tests COMMAND zima_cpp_planar_motion_tests)

    add_executable(zima_cpp_planar_motion_gpu_tests tests/planar_motion_gpu_tests.cpp)
    target_link_libraries(zima_cpp_planar_motion_gpu_tests PRIVATE zima_assembly_motion_view zima_kernel_occt)
    add_test(NAME zima_cpp_planar_motion_gpu_tests COMMAND zima_cpp_planar_motion_gpu_tests)

    add_executable(zima_cpp_planar_motion_input_tests tests/planar_motion_input_tests.cpp)
    target_link_libraries(zima_cpp_planar_motion_input_tests PRIVATE zima_assembly_motion_view zima_kernel_occt)
    add_test(NAME zima_cpp_planar_motion_input_tests COMMAND zima_cpp_planar_motion_input_tests)

    add_executable(zima_cpp_motion_control_gui_tests tests/motion_control_gui_tests.cpp)
    target_link_libraries(zima_cpp_motion_control_gui_tests PRIVATE zima_assembly_motion_view zima_kernel_occt)
    add_test(NAME zima_cpp_motion_control_gui_tests COMMAND zima_cpp_motion_control_gui_tests)
    add_executable(zima_cpp_rigid_motion_view_tests tests/rigid_motion_view_tests.cpp)
    target_link_libraries(zima_cpp_rigid_motion_view_tests PRIVATE zima_assembly_motion_view zima_kernel_occt)
    add_test(NAME zima_cpp_rigid_motion_view_tests COMMAND zima_cpp_rigid_motion_view_tests)

    add_executable(zima_cpp_rigid_scene_tests tests/rigid_scene_tests.cpp)
    target_link_libraries(zima_cpp_rigid_scene_tests PRIVATE zima_viewer)
    add_test(NAME zima_cpp_rigid_scene_tests COMMAND zima_cpp_rigid_scene_tests)

    add_executable(zima_cpp_rigid_scene_gpu_tests tests/rigid_scene_gpu_tests.cpp)
    target_link_libraries(zima_cpp_rigid_scene_gpu_tests PRIVATE zima_viewer)
    add_test(NAME zima_cpp_rigid_scene_gpu_tests COMMAND zima_cpp_rigid_scene_gpu_tests)

    add_executable(zima_convert_assembly_52 tools/convert_assembly_52.cpp)
    target_link_libraries(zima_convert_assembly_52 PRIVATE zima_assembly)

    add_executable(zima_convert_assembly_53 tools/convert_assembly_53.cpp)
    target_link_libraries(zima_convert_assembly_53 PRIVATE zima_assembly)
    add_executable(zima_convert_assembly_54 EXCLUDE_FROM_ALL tools/convert_assembly_54.cpp)
    target_link_libraries(zima_convert_assembly_54 PRIVATE zima_assembly)
    add_executable(zima_convert_part_58 EXCLUDE_FROM_ALL tools/convert_part_58.cpp)
    target_link_libraries(zima_convert_part_58 PRIVATE zima_document_core zima_kernel_occt)

    add_executable(zima_cpp_assembly_collision_tests tests/assembly_collision_tests.cpp)
    target_link_libraries(zima_cpp_assembly_collision_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_assembly_collision_tests COMMAND zima_cpp_assembly_collision_tests)
    add_executable(zima_cpp_assembly_weld_tests tests/assembly_weld_tests.cpp)
    target_link_libraries(zima_cpp_assembly_weld_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_assembly_weld_tests COMMAND zima_cpp_assembly_weld_tests)
    add_test(NAME zima_cpp_assembly_weld_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assembly_weld_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_WELD_ONLY=1"
        TIMEOUT 150 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_assembly_contract_tests tests/assembly_contract_tests.cpp)
    add_executable(zima_cpp_assembly_fem_definition_tests tests/assembly_fem_definition_tests.cpp)
    target_link_libraries(zima_cpp_assembly_fem_definition_tests PRIVATE zima_assembly)
    add_test(NAME zima_cpp_assembly_fem_definition_tests COMMAND zima_cpp_assembly_fem_definition_tests)
    add_executable(zima_cpp_assembly_fem_storage_tests tests/assembly_fem_storage_tests.cpp)
    target_link_libraries(zima_cpp_assembly_fem_storage_tests PRIVATE zima_assembly)
    add_test(NAME zima_cpp_assembly_fem_storage_tests COMMAND zima_cpp_assembly_fem_storage_tests)
    add_executable(zima_cpp_assembly_fem_operations_tests tests/assembly_fem_operations_tests.cpp)
    target_link_libraries(zima_cpp_assembly_fem_operations_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_assembly_fem_operations_tests COMMAND zima_cpp_assembly_fem_operations_tests)
    add_executable(zima_cpp_sketch_truss_tests tests/sketch_truss_tests.cpp)
    target_link_libraries(zima_cpp_sketch_truss_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_sketch_truss_tests COMMAND zima_cpp_sketch_truss_tests)
    add_executable(zima_tolerance_tests tests/tolerance_tests.cpp)
    target_link_libraries(zima_tolerance_tests PRIVATE zima_workspace zima_kernel_occt Qt6::Core)
    add_test(NAME zima_tolerance_tests COMMAND zima_tolerance_tests)
    set_tests_properties(zima_tolerance_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_frame_layout_tests tests/frame_layout_tests.cpp)
    target_link_libraries(zima_frame_layout_tests PRIVATE zima_workspace)
    add_test(NAME zima_frame_layout_tests COMMAND zima_frame_layout_tests)
    add_executable(zima_point_profile_tests tests/point_profile_tests.cpp)
    target_compile_options(zima_point_profile_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
    target_link_libraries(zima_point_profile_tests PRIVATE zima_workspace zima_kernel_occt Qt6::Core TKTopAlgo)
    add_test(NAME zima_point_profile_tests COMMAND zima_point_profile_tests)
    set_tests_properties(zima_point_profile_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_wind_tunnel_tests tests/wind_tunnel_tests.cpp)
    target_link_libraries(zima_wind_tunnel_tests PRIVATE zima_wind_tunnel
        TKernel TKMath TKG3d TKBRep TKTopAlgo TKPrim TKBO TKDESTEP TKXSBase)
    add_test(NAME zima_wind_tunnel_tests COMMAND zima_wind_tunnel_tests)
    add_executable(zima_airfoil_mesh_tests tests/airfoil_mesh_tests.cpp)
    target_link_libraries(zima_airfoil_mesh_tests PRIVATE zima_airfoil_mesh)
    add_test(NAME zima_airfoil_mesh_tests COMMAND zima_airfoil_mesh_tests)
    add_executable(zima_airfoil_fem_tests tests/airfoil_fem_tests.cpp app/airfoil_fem.cpp)
    target_link_libraries(zima_airfoil_fem_tests PRIVATE zima_flow zima_fem_statics)
    add_test(NAME zima_airfoil_fem_tests COMMAND zima_airfoil_fem_tests)
    add_executable(zima_airfoil_tests tests/airfoil_tests.cpp)
    target_link_libraries(zima_airfoil_tests PRIVATE zima_flow zima_document_core)
    add_test(NAME zima_airfoil_tests COMMAND zima_airfoil_tests)
    add_executable(zima_flow_tests tests/venturi_tests.cpp)
    target_link_libraries(zima_flow_tests PRIVATE zima_flow)
    add_test(NAME zima_flow_tests COMMAND zima_flow_tests)

    add_executable(zima_cpp_truss_storage_tests tests/truss_storage_tests.cpp)
    target_include_directories(zima_cpp_truss_storage_tests PRIVATE app)
    target_link_libraries(zima_cpp_truss_storage_tests PRIVATE zima_workspace zima_ui Qt6::Widgets)
    target_link_options(zima_cpp_truss_storage_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_truss_storage_tests COMMAND zima_cpp_truss_storage_tests)
    add_test(NAME zima_cpp_arch_bridge_example COMMAND zima_cpp_truss_storage_tests --test-bridge
        "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/07-ARCH-BRIDGE/Arch-Bridge.prtz")
    set_tests_properties(zima_cpp_truss_storage_tests zima_cpp_arch_bridge_example PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_assembly_fem_sources_tests tests/assembly_fem_sources_tests.cpp)
    target_link_libraries(zima_cpp_assembly_fem_sources_tests PRIVATE zima_workspace TKTopAlgo)
    add_test(NAME zima_cpp_assembly_fem_sources_tests COMMAND zima_cpp_assembly_fem_sources_tests)
    target_link_libraries(zima_cpp_assembly_contract_tests PRIVATE
        zima_assembly zima_kernel_occt zima_viewer)
    target_link_options(zima_cpp_assembly_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_assembly_contract_tests COMMAND zima_cpp_assembly_contract_tests)
    set_tests_properties(zima_cpp_assembly_contract_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_workspace_contract_tests tests/workspace_contract_tests.cpp)
    target_link_libraries(zima_cpp_workspace_contract_tests PRIVATE
        zima_workspace zima_kernel_occt)
    add_test(NAME zima_cpp_workspace_contract_tests COMMAND zima_cpp_workspace_contract_tests)
    add_executable(zima_cpp_assembly_chain_tests tests/assembly_chain_tests.cpp)
    target_link_libraries(zima_cpp_assembly_chain_tests PRIVATE zima_workspace zima_kernel_occt)
    add_test(NAME zima_cpp_assembly_chain_tests COMMAND zima_cpp_assembly_chain_tests)
    add_executable(zima_cpp_sketch_check_tests tests/sketch_check_tests.cpp)
    target_link_libraries(zima_cpp_sketch_check_tests PRIVATE zima_sketcher zima_symbols)
    add_test(NAME zima_cpp_sketch_check_tests COMMAND zima_cpp_sketch_check_tests)
    add_executable(zima_cpp_sketch_serialization_tests tests/sketch_serialization_tests.cpp)
    add_executable(zima_cpp_sketch_symmetric_junction_tests tests/sketch_symmetric_junction_tests.cpp)
    target_link_libraries(zima_cpp_sketch_symmetric_junction_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_symmetric_junction_tests COMMAND zima_cpp_sketch_symmetric_junction_tests)
    target_link_libraries(zima_cpp_sketch_serialization_tests PRIVATE zima_sketcher zima_symbols)
    target_compile_options(zima_cpp_sketch_serialization_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_sketch_serialization_tests COMMAND zima_cpp_sketch_serialization_tests)
    add_executable(zima_cpp_sketcher_contract_tests tests/sketcher_contract_tests.cpp)
    add_executable(zima_cpp_curve_fillet_tests tests/curve_fillet_tests.cpp)
    target_link_libraries(zima_cpp_curve_fillet_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_curve_fillet_contract COMMAND zima_cpp_curve_fillet_tests)
    set_tests_properties(zima_cpp_curve_fillet_contract PROPERTIES LABELS "mandatory;sketcher")
    if(MSVC)
        # Match the GUI stack reserve for native-document fixture loading.
        target_link_options(zima_cpp_sketcher_contract_tests PRIVATE /STACK:8388608)
    endif()
    target_link_libraries(zima_cpp_sketcher_contract_tests PRIVATE
        zima_sketcher zima_viewer zima_document_core)
    add_test(NAME zima_cpp_sketcher_contract_tests COMMAND zima_cpp_sketcher_contract_tests)
    add_executable(zima_cpp_sketch_mechanism_tests tests/sketch_mechanism_tests.cpp)
    add_executable(zima_cpp_sketch_contour_drag_tests tests/sketch_contour_drag_tests.cpp)
    add_executable(zima_cpp_three_point_arc_tests tests/three_point_arc_tests.cpp)
    add_executable(zima_cpp_sketch_profile_transfer_tests tests/sketch_profile_transfer_tests.cpp)
    add_executable(zima_cpp_curve_axis_tests tests/curve_axis_tests.cpp)
    target_link_libraries(zima_cpp_curve_axis_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_curve_axis_tests COMMAND zima_cpp_curve_axis_tests)
    target_link_libraries(zima_cpp_sketch_profile_transfer_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_profile_transfer_tests COMMAND zima_cpp_sketch_profile_transfer_tests)
    add_executable(zima_cpp_linked_sketch_profile_tests tests/linked_sketch_profile_tests.cpp)
    target_link_libraries(zima_cpp_linked_sketch_profile_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_linked_sketch_profile_tests COMMAND zima_cpp_linked_sketch_profile_tests)
    target_link_libraries(zima_cpp_three_point_arc_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_three_point_arc_tests COMMAND zima_cpp_three_point_arc_tests)
    target_link_libraries(zima_cpp_sketch_contour_drag_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_contour_drag_tests COMMAND zima_cpp_sketch_contour_drag_tests)
    target_link_libraries(zima_cpp_sketch_mechanism_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_mechanism_tests COMMAND zima_cpp_sketch_mechanism_tests)
    add_executable(zima_cpp_sketch_engineering_profile_tests tests/sketch_engineering_profile_tests.cpp)
    target_link_libraries(zima_cpp_sketch_engineering_profile_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_engineering_profile_tests COMMAND zima_cpp_sketch_engineering_profile_tests)
    add_executable(zima_cpp_sketch_trim_fragment_tests tests/sketch_trim_fragment_tests.cpp)
    target_link_libraries(zima_cpp_sketch_trim_fragment_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_trim_fragment_tests COMMAND zima_cpp_sketch_trim_fragment_tests)
    add_executable(zima_cpp_sketch_trim_contact_tests tests/sketch_trim_contact_tests.cpp)
    target_link_libraries(zima_cpp_sketch_trim_contact_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_trim_contact_tests COMMAND zima_cpp_sketch_trim_contact_tests)
    add_executable(zima_cpp_sketch_angle_sector_tests tests/sketch_angle_sector_tests.cpp)
    target_link_libraries(zima_cpp_sketch_angle_sector_tests PRIVATE zima_sketcher zima_document_core)
    add_test(NAME zima_cpp_sketch_angle_sector_tests COMMAND zima_cpp_sketch_angle_sector_tests)
    add_test(NAME zima_cpp_sketch_mirror_center_drag_tests COMMAND zima_cpp_sketcher_contract_tests)
    set_tests_properties(zima_cpp_sketch_mirror_center_drag_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_MIRROR_DRAG_ONLY=1")
    add_test(NAME zima_cpp_sketch_external_midpoint_tests COMMAND zima_cpp_sketcher_contract_tests)
    set_tests_properties(zima_cpp_sketch_external_midpoint_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_EXTERNAL_MIDPOINT_ONLY=1")
    add_test(NAME zima_cpp_perpendicular_junction_tests COMMAND zima_cpp_sketcher_contract_tests)
    set_tests_properties(zima_cpp_perpendicular_junction_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_PERPENDICULAR_JUNCTION_ONLY=1" TIMEOUT 180)
    add_executable(zima_cpp_rounded_tangent_wing_tests tests/rounded_tangent_wing_tests.cpp)
    add_executable(zima_cpp_rolled_l_profile_tests tests/rolled_l_profile_tests.cpp)
    target_link_libraries(zima_cpp_rolled_l_profile_tests PRIVATE zima_sketcher)
    target_compile_options(zima_cpp_rolled_l_profile_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_rolled_l_profile_tests COMMAND zima_cpp_rolled_l_profile_tests)
    set_tests_properties(zima_cpp_rolled_l_profile_tests PROPERTIES TIMEOUT 180)
    target_link_libraries(zima_cpp_rounded_tangent_wing_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_rounded_tangent_wing_tests COMMAND zima_cpp_rounded_tangent_wing_tests)
    set_tests_properties(zima_cpp_rounded_tangent_wing_tests PROPERTIES TIMEOUT 300)
    add_executable(zima_cpp_midpoint_profile_tests tests/midpoint_profile_tests.cpp)
    target_link_libraries(zima_cpp_midpoint_profile_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_midpoint_profile_tests COMMAND zima_cpp_midpoint_profile_tests)
    add_executable(zima_cpp_equal_circle_dimension_tests tests/equal_circle_dimension_tests.cpp)
    target_link_libraries(zima_cpp_equal_circle_dimension_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_equal_circle_dimension_tests COMMAND zima_cpp_equal_circle_dimension_tests "${CMAKE_BINARY_DIR}/equal-circle-fixture.prtz")
    set_tests_properties(zima_cpp_equal_circle_dimension_tests PROPERTIES FIXTURES_SETUP equal_circle_fixture)
    add_test(NAME zima_cpp_equal_circle_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/equal-circle-gui")
    set_tests_properties(zima_cpp_equal_circle_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EQUAL_CIRCLE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240 FIXTURES_REQUIRED equal_circle_fixture)
    add_test(NAME zima_cpp_command_guidance_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/command-guidance-gui")
    set_tests_properties(zima_cpp_command_guidance_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COMMAND_GUIDANCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240)
    add_test(NAME zima_cpp_midpoint_profile_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/midpoint-profile-gui")
    set_tests_properties(zima_cpp_midpoint_profile_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MIDPOINT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_trimmed_rectangle_arc_tests COMMAND zima_cpp_sketcher_contract_tests)
    add_executable(zima_cpp_trimmed_rectangle_extrusion_tests tests/trimmed_rectangle_extrusion_tests.cpp)
    target_link_libraries(zima_cpp_trimmed_rectangle_extrusion_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_trimmed_rectangle_extrusion_tests COMMAND zima_cpp_trimmed_rectangle_extrusion_tests)
    set_tests_properties(zima_cpp_trimmed_rectangle_arc_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_TRIMMED_RECTANGLE_ARC=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/trimmed-rectangle-circle.json" TIMEOUT 180)
    add_test(NAME zima_cpp_circle_endpoint_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_circle_endpoint_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CIRCLE_ENDPOINT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_trim_native_junction_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/trim-native-junction-gui")
    set_tests_properties(zima_cpp_trim_native_junction_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TRIM_JUNCTION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_trimmed_rectangle_arc_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_trimmed_rectangle_arc_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_RECTANGLE_ARC_DIMENSIONS_ONLY=1;ZIMA_FORM_EDGE_SKETCH_FIXTURE=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/trimmed-rectangle-circle.json"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_native_tangent_contact_tests COMMAND zima_cpp_sketcher_contract_tests)
    add_test(NAME zima_cpp_double_circle_tangent_tests COMMAND zima_cpp_sketcher_contract_tests)
    add_test(NAME zima_cpp_copied_circle_contact_tests COMMAND zima_cpp_sketcher_contract_tests)
    set_tests_properties(zima_cpp_copied_circle_contact_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_COPIED_CIRCLE_ONLY=1" TIMEOUT 300)
    add_test(NAME zima_cpp_copied_circle_contact_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/copied-circle-contact-gui")
    set_tests_properties(zima_cpp_copied_circle_contact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_KEYPOINT_CONTACT_ONLY=1;ZIMA_VERIFY_NATIVE_CURVE_CONTACT_ONLY=1;ZIMA_VERIFY_DOUBLE_CIRCLE_UI_ONLY=1;ZIMA_VERIFY_COPIED_CIRCLE_UI_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300)
    add_test(NAME zima_cpp_trim_contact_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/trim-contact-gui")
    set_tests_properties(zima_cpp_trim_contact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_KEYPOINT_CONTACT_ONLY=1;ZIMA_VERIFY_NATIVE_CURVE_CONTACT_ONLY=1;ZIMA_VERIFY_TRIM_CONTACT_UI_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_polyline_arc_contact_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/polyline-arc-contact-gui")
    set_tests_properties(zima_cpp_polyline_arc_contact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ENDPOINT_PRIORITY_ONLY=1;ZIMA_VERIFY_POLYLINE_ARC_CONTACT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300)
    add_test(NAME zima_cpp_endpoint_contact_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/endpoint-contact-gui")
    set_tests_properties(zima_cpp_endpoint_contact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ENDPOINT_PRIORITY_ONLY=1;ZIMA_VERIFY_ENDPOINT_CONTACT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300)
    set_tests_properties(zima_cpp_double_circle_tangent_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_DOUBLE_CIRCLE_ONLY=1" TIMEOUT 900)
    add_test(NAME zima_cpp_double_circle_tangent_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/double-circle-tangent-gui")
    set_tests_properties(zima_cpp_double_circle_tangent_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_KEYPOINT_CONTACT_ONLY=1;ZIMA_VERIFY_NATIVE_CURVE_CONTACT_ONLY=1;ZIMA_VERIFY_DOUBLE_CIRCLE_UI_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 900)
    add_test(NAME zima_cpp_native_arc_axis_tests COMMAND zima_cpp_sketcher_contract_tests)
    set_tests_properties(zima_cpp_native_arc_axis_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_ARC_AXIS_ONLY=1" TIMEOUT 180)
    set_tests_properties(zima_cpp_native_tangent_contact_tests PROPERTIES
        ENVIRONMENT "ZIMA_CPP_VERIFY_NATIVE_CURVE_CONTACT=1" TIMEOUT 120)
    add_test(NAME zima_cpp_native_tangent_contact_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_combined_endpoint_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sketch-combined-endpoint-gui")
    set_tests_properties(zima_cpp_sketch_combined_endpoint_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_COMBINED_ENDPOINT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300)
    add_test(NAME zima_cpp_native_arc_axis_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_native_arc_axis_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_KEYPOINT_CONTACT_ONLY=1;ZIMA_VERIFY_NATIVE_CURVE_CONTACT_ONLY=1;ZIMA_VERIFY_ARC_AXIS_UI_ONLY=1;ZIMA_NATIVE_CONTACT_SOURCE=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/form-koule-shared-arcs.json"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 900)
    set_tests_properties(zima_cpp_native_tangent_contact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_KEYPOINT_CONTACT_ONLY=1;ZIMA_VERIFY_NATIVE_CURVE_CONTACT_ONLY=1;ZIMA_NATIVE_CONTACT_SOURCE=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/form-koule-shared-arcs.json"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_executable(zima_cpp_sketch_keypoint_contact_tests tests/sketch_keypoint_contact_tests.cpp)
    add_executable(zima_cpp_external_profile_target_tests tests/external_profile_target_tests.cpp)
    target_link_libraries(zima_cpp_external_profile_target_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_external_profile_target_tests COMMAND zima_cpp_external_profile_target_tests)
    target_link_libraries(zima_cpp_sketch_keypoint_contact_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_keypoint_contact_tests COMMAND zima_cpp_sketch_keypoint_contact_tests)
    add_test(NAME zima_cpp_sketch_keypoint_contact_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_keypoint_contact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_KEYPOINT_CONTACT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_executable(zima_cpp_rectilinear_solver_tests tests/rectilinear_solver_tests.cpp)
    target_link_libraries(zima_cpp_rectilinear_solver_tests PRIVATE zima_document_core)
    target_compile_definitions(zima_cpp_rectilinear_solver_tests PRIVATE
        ZIMA_TEST_BINARY_DIR="${CMAKE_BINARY_DIR}")
    add_test(NAME zima_cpp_rectilinear_solver_tests COMMAND zima_cpp_rectilinear_solver_tests)
    add_test(NAME zima_cpp_parallel_profile_dimension_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_parallel_profile_dimension_ui_contract PROPERTIES
        DEPENDS zima_cpp_rectilinear_solver_tests
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PROFILE_DIMENSION_FILE=${CMAKE_BINARY_DIR}/parallel-profile-ui.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_executable(zima_cpp_interchange_contract_tests tests/interchange_contract_tests.cpp)
    target_link_libraries(zima_cpp_interchange_contract_tests PRIVATE zima_interchange)
    add_test(NAME zima_cpp_interchange_contract_tests COMMAND zima_cpp_interchange_contract_tests)
    add_executable(zima_cpp_model_calculation_tests tests/model_calculation_tests.cpp)
    target_link_libraries(zima_cpp_model_calculation_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_model_calculation_tests COMMAND zima_cpp_model_calculation_tests)
    add_executable(zima_cpp_midpoint_placement_tests tests/midpoint_placement_tests.cpp)
    add_executable(zima_cpp_reference_path_tests tests/reference_path_tests.cpp)
    target_include_directories(zima_cpp_reference_path_tests PRIVATE modules/kernel_api/include)
    target_link_libraries(zima_cpp_reference_path_tests PRIVATE nlohmann_json::nlohmann_json Threads::Threads)
    add_test(NAME zima_cpp_reference_path_tests COMMAND zima_cpp_reference_path_tests)
    add_executable(zima_cpp_body_snapshot_tests tests/body_snapshot_tests.cpp)
    target_link_libraries(zima_cpp_body_snapshot_tests PRIVATE zima_kernel_api Threads::Threads)
    add_test(NAME zima_cpp_body_snapshot_tests COMMAND zima_cpp_body_snapshot_tests)
    add_executable(zima_cpp_perpendicular_placement_tests tests/perpendicular_placement_tests.cpp)
    target_link_libraries(zima_cpp_perpendicular_placement_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_perpendicular_placement_tests COMMAND zima_cpp_perpendicular_placement_tests)
    add_executable(zima_cpp_perpendicular_placement_history_tests tests/perpendicular_placement_history_tests.cpp)
    target_link_libraries(zima_cpp_perpendicular_placement_history_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_perpendicular_placement_history_tests COMMAND zima_cpp_perpendicular_placement_history_tests)
    set_tests_properties(zima_cpp_perpendicular_placement_history_tests PROPERTIES TIMEOUT 600)
    add_executable(zima_cpp_perpendicular_placement_ui_tests tests/perpendicular_placement_ui_tests.cpp)
    target_link_libraries(zima_cpp_perpendicular_placement_ui_tests PRIVATE zima_ui zima_document_core Qt6::Widgets)
    target_compile_options(zima_cpp_perpendicular_placement_ui_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_perpendicular_placement_ui_tests COMMAND zima_cpp_perpendicular_placement_ui_tests)
    set_tests_properties(zima_cpp_perpendicular_placement_ui_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    target_link_libraries(zima_cpp_midpoint_placement_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_midpoint_placement_tests COMMAND zima_cpp_midpoint_placement_tests)
    add_executable(zima_cpp_hole_rollback_tests tests/hole_rollback_tests.cpp)
    target_link_libraries(zima_cpp_hole_rollback_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_hole_rollback_tests COMMAND zima_cpp_hole_rollback_tests)
    if(WIN32)
        add_test(NAME zima_cpp_numeric_value_locks_windows_contract COMMAND zima_cpp_ui_contract_tests)
        set_tests_properties(zima_cpp_numeric_value_locks_windows_contract PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=windows;ZIMA_VERIFY_VALUE_LOCKS_ONLY=1")
    endif()
    add_executable(zima_cpp_native_documents_tests tests/native_documents_tests.cpp)
    add_executable(zima_cpp_fastener_library_contract_tests tests/fastener_library_contract_tests.cpp)
    target_link_libraries(zima_cpp_fastener_library_contract_tests PRIVATE zima_workspace TKTopAlgo)
    add_executable(zima_cpp_silhouette_ui_contract_tests tests/silhouette_ui_contract_tests.cpp)
    target_link_libraries(zima_cpp_silhouette_ui_contract_tests PRIVATE zima_workspace zima_viewer)
    add_executable(zima_cpp_drawing_projection_benchmark tests/drawing_projection_benchmark.cpp)
    target_link_libraries(zima_cpp_drawing_projection_benchmark PRIVATE zima_workspace)
    target_link_libraries(zima_cpp_native_documents_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_native_documents_tests COMMAND zima_cpp_native_documents_tests)
    set_tests_properties(zima_cpp_native_documents_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_workspace_publication_tests tests/workspace_publication_tests.cpp)
    target_link_libraries(zima_cpp_workspace_publication_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_workspace_publication_tests COMMAND zima_cpp_workspace_publication_tests)

    add_executable(zima_cpp_document_session_transaction_tests tests/document_session_transaction_tests.cpp)
    target_link_libraries(zima_cpp_document_session_transaction_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_document_session_transaction_tests COMMAND zima_cpp_document_session_transaction_tests)

    add_executable(zima_cpp_file_rename_command_tests tests/file_rename_command_tests.cpp)
    target_link_libraries(zima_cpp_file_rename_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_file_rename_command_tests COMMAND zima_cpp_file_rename_command_tests)

    add_executable(zima_cpp_file_relocation_state_tests tests/file_relocation_state_tests.cpp)
    target_link_libraries(zima_cpp_file_relocation_state_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_file_relocation_state_tests COMMAND zima_cpp_file_relocation_state_tests)

    add_executable(zima_cpp_file_removal_command_tests tests/file_removal_command_tests.cpp)
    target_link_libraries(zima_cpp_file_removal_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_file_removal_command_tests COMMAND zima_cpp_file_removal_command_tests)

    add_executable(zima_cpp_document_operations_tests tests/document_operations_tests.cpp)
    add_executable(zima_cpp_save_properties_tests tests/save_properties_tests.cpp)
    add_executable(zima_cpp_symbol_anchor_tests tests/symbol_anchor_tests.cpp)
    add_executable(zima_cpp_symbol_explode_tests tests/symbol_explode_tests.cpp)
    target_link_libraries(zima_cpp_symbol_explode_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_symbol_explode_tests COMMAND zima_cpp_symbol_explode_tests)
    set_tests_properties(zima_cpp_symbol_explode_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_symbol_anchor_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_symbol_anchor_tests COMMAND zima_cpp_symbol_anchor_tests)
    target_link_libraries(zima_cpp_save_properties_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_save_properties_tests COMMAND zima_cpp_save_properties_tests)
    target_link_libraries(zima_cpp_document_operations_tests PRIVATE zima_workspace)
    # This combined persistence matrix retains complete model fixtures while
    # validating embedded FORM definitions. Match the application's stack.
    target_link_options(zima_cpp_document_operations_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_document_operations_tests COMMAND zima_cpp_document_operations_tests)
    add_executable(zima_mcp_stdio_tests tests/mcp_stdio_tests.cpp)
    target_link_libraries(zima_mcp_stdio_tests PRIVATE zima_commands Qt6::Core)
    target_compile_options(zima_mcp_stdio_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_dependencies(zima_mcp_stdio_tests zima-cad-cli)
    add_test(NAME zima_mcp_stdio COMMAND zima_mcp_stdio_tests "$<TARGET_FILE:zima-cad-cli>")
    set_tests_properties(zima_mcp_stdio PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)

    add_executable(zima_cpp_cli_process_tests tests/cli_process_tests.cpp cli/runner.cpp cli/settings.cpp)
    target_link_libraries(zima_cpp_cli_process_tests PRIVATE zima_mcp Qt6::Core)
    # The protocol matrix exceeds MSVC's standard COFF section limit.
    target_compile_options(zima_cpp_cli_process_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
    # Its single native protocol matrix also retains many complete document
    # fixtures at once. Match the other combined Windows regression binaries
    # instead of depending on MSVC's 1 MiB executable-stack default.
    target_link_options(zima_cpp_cli_process_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_dependencies(zima_cpp_cli_process_tests zima-cad-cli)
    add_test(NAME zima_cpp_cli_process_tests COMMAND zima_cpp_cli_process_tests "$<TARGET_FILE:zima-cad-cli>")
    set_tests_properties(zima_cpp_cli_process_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_executable(zima_cpp_drawing_image_command_tests tests/drawing_image_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_image_command_tests PRIVATE zima_command_host)
    add_dependencies(zima_cpp_drawing_image_command_tests zima-cad-cli)
    add_test(NAME zima_cpp_drawing_image_command_tests COMMAND zima_cpp_drawing_image_command_tests)
    set_tests_properties(zima_cpp_drawing_image_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_drawing_dxf_command_tests tests/drawing_dxf_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_dxf_command_tests PRIVATE zima_command_host)
    add_dependencies(zima_cpp_drawing_dxf_command_tests zima-cad-cli)
    add_test(NAME zima_cpp_drawing_dxf_command_tests COMMAND zima_cpp_drawing_dxf_command_tests)
    set_tests_properties(zima_cpp_drawing_dxf_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_drawing_pdf_command_tests tests/drawing_pdf_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_pdf_command_tests PRIVATE zima_command_host)
    add_dependencies(zima_cpp_drawing_pdf_command_tests zima-cad-cli)
    add_test(NAME zima_cpp_drawing_pdf_command_tests COMMAND zima_cpp_drawing_pdf_command_tests)
    set_tests_properties(zima_cpp_drawing_pdf_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_pin_library_tests tests/pin_library_tests.cpp)
    target_link_libraries(zima_cpp_pin_library_tests PRIVATE zima_command_host)
    target_link_options(zima_cpp_pin_library_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_pin_library_tests COMMAND zima_cpp_pin_library_tests)
    set_tests_properties(zima_cpp_pin_library_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_drawing_title_command_tests tests/drawing_title_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_title_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_title_command_tests COMMAND zima_cpp_drawing_title_command_tests)
    set_tests_properties(zima_cpp_drawing_title_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_drawing_dimension_command_tests tests/drawing_dimension_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_dimension_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_dimension_command_tests COMMAND zima_cpp_drawing_dimension_command_tests)
    set_tests_properties(zima_cpp_drawing_dimension_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_drawing_label_command_tests tests/drawing_label_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_label_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_label_command_tests COMMAND zima_cpp_drawing_label_command_tests)
    set_tests_properties(zima_cpp_drawing_label_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_mirror_annotation_tests tests/mirror_annotation_tests.cpp)
    target_link_libraries(zima_cpp_mirror_annotation_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_mirror_annotation_tests COMMAND zima_cpp_mirror_annotation_tests)
    add_executable(zima_cpp_drawing_annotation_command_tests tests/drawing_annotation_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_annotation_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_annotation_command_tests COMMAND zima_cpp_drawing_annotation_command_tests)
    set_tests_properties(zima_cpp_drawing_annotation_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_dxf_spline_import_tests tests/dxf_spline_import_tests.cpp)
    target_link_libraries(zima_cpp_dxf_spline_import_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_dxf_spline_import_tests COMMAND zima_cpp_dxf_spline_import_tests)
    set_tests_properties(zima_cpp_dxf_spline_import_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_dxf_point_import_tests tests/dxf_point_import_tests.cpp)
    target_link_libraries(zima_cpp_dxf_point_import_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_dxf_point_import_tests COMMAND zima_cpp_dxf_point_import_tests)
    set_tests_properties(zima_cpp_dxf_point_import_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_dxf_detail_export_tests tests/dxf_detail_export_tests.cpp)
    target_link_libraries(zima_cpp_dxf_detail_export_tests PRIVATE zima_interchange)
    add_test(NAME zima_cpp_dxf_detail_export_tests COMMAND zima_cpp_dxf_detail_export_tests)
    add_executable(zima_cpp_drawing_hatch_command_tests tests/drawing_hatch_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_hatch_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_hatch_command_tests COMMAND zima_cpp_drawing_hatch_command_tests)
    set_tests_properties(zima_cpp_drawing_hatch_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_drawing_view_command_tests tests/drawing_view_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_view_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_view_command_tests COMMAND zima_cpp_drawing_view_command_tests)
    set_tests_properties(zima_cpp_drawing_view_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_drawing_command_tests tests/drawing_command_tests.cpp)
    target_link_libraries(zima_cpp_drawing_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_command_tests COMMAND zima_cpp_drawing_command_tests)
    set_tests_properties(zima_cpp_drawing_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_nested_copy_reference_tests tests/nested_copy_reference_tests.cpp)
    target_link_libraries(zima_cpp_nested_copy_reference_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_nested_copy_reference_tests COMMAND zima_cpp_nested_copy_reference_tests)

    add_executable(zima_cpp_assembly_reference_summary_tests tests/assembly_reference_summary_tests.cpp)
    target_link_libraries(zima_cpp_assembly_reference_summary_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_reference_summary_tests COMMAND zima_cpp_assembly_reference_summary_tests)
    add_executable(zima_cpp_context_reference_transaction_tests tests/context_reference_transaction_tests.cpp)
    target_link_libraries(zima_cpp_context_reference_transaction_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_context_reference_transaction_tests COMMAND zima_cpp_context_reference_transaction_tests)
    add_executable(zima_cpp_owned_reference_refresh_tests tests/owned_reference_refresh_tests.cpp)
    target_link_libraries(zima_cpp_owned_reference_refresh_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_owned_reference_refresh_tests COMMAND zima_cpp_owned_reference_refresh_tests)

    add_executable(zima_cpp_context_reference_refresh_tests tests/context_reference_refresh_tests.cpp)
    target_link_libraries(zima_cpp_context_reference_refresh_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_context_reference_refresh_tests COMMAND zima_cpp_context_reference_refresh_tests)

    add_executable(zima_cpp_document_dependency_tests tests/document_dependency_tests.cpp)
    target_link_libraries(zima_cpp_document_dependency_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_document_dependency_tests COMMAND zima_cpp_document_dependency_tests)

    add_executable(zima_cpp_context_reference_geometry_tests tests/context_reference_geometry_tests.cpp)
    target_link_libraries(zima_cpp_context_reference_geometry_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_context_reference_geometry_tests COMMAND zima_cpp_context_reference_geometry_tests)

    add_executable(zima_cpp_reference_geometry_transform_tests tests/reference_geometry_transform_tests.cpp)
    target_link_libraries(zima_cpp_reference_geometry_transform_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_reference_geometry_transform_tests COMMAND zima_cpp_reference_geometry_transform_tests)

    add_executable(zima_cpp_component_activation_command_tests tests/component_activation_command_tests.cpp)
    target_link_libraries(zima_cpp_component_activation_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_component_activation_command_tests COMMAND zima_cpp_component_activation_command_tests)
    set_tests_properties(zima_cpp_component_activation_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_component_source_tests tests/component_source_tests.cpp)
    target_link_libraries(zima_cpp_component_source_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_component_source_tests COMMAND zima_cpp_component_source_tests)
    set_tests_properties(zima_cpp_component_source_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_component_removal_command_tests tests/component_removal_command_tests.cpp)
    target_link_libraries(zima_cpp_component_removal_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_component_removal_command_tests COMMAND zima_cpp_component_removal_command_tests)
    set_tests_properties(zima_cpp_component_removal_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_component_property_command_tests tests/component_property_command_tests.cpp)
    target_link_libraries(zima_cpp_component_property_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_component_property_command_tests COMMAND zima_cpp_component_property_command_tests)
    set_tests_properties(zima_cpp_component_property_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_component_command_tests tests/component_command_tests.cpp)
    target_link_libraries(zima_cpp_component_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_component_command_tests COMMAND zima_cpp_component_command_tests)
    set_tests_properties(zima_cpp_component_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_material_library_tests tests/material_library_tests.cpp)
    target_link_libraries(zima_cpp_material_library_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_material_library_tests COMMAND zima_cpp_material_library_tests)
    set_tests_properties(zima_cpp_material_library_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_family_table_tests tests/family_table_tests.cpp)
    add_executable(zima_cpp_render_document_tests tests/render_document_tests.cpp)
    add_executable(zima_cpp_render_image_tests tests/render_image_tests.cpp)
    target_link_libraries(zima_cpp_render_image_tests PRIVATE zima_render zima_kernel_occt Qt6::Gui)
    add_test(NAME zima_cpp_render_image_tests COMMAND zima_cpp_render_image_tests)
    target_link_libraries(zima_cpp_render_document_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_render_document_tests COMMAND zima_cpp_render_document_tests)
    add_executable(zima_cpp_render_operations_tests tests/render_operations_tests.cpp)
    add_executable(zima_cpp_cam_operations_tests tests/cam_operations_tests.cpp)
    target_link_libraries(zima_cpp_cam_operations_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_cam_operations_tests COMMAND zima_cpp_cam_operations_tests)
    add_executable(zima_cpp_cam_calculation_tests tests/cam_calculation_tests.cpp)
    target_link_libraries(zima_cpp_cam_calculation_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_cam_calculation_tests COMMAND zima_cpp_cam_calculation_tests)
    target_link_libraries(zima_cpp_render_operations_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_render_operations_tests COMMAND zima_cpp_render_operations_tests)
    add_executable(zima_cpp_fem_document_tests tests/fem_document_tests.cpp)
    target_link_libraries(zima_cpp_fem_document_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_fem_document_tests COMMAND zima_cpp_fem_document_tests)
    add_executable(zima_cpp_fem_operations_tests tests/fem_operations_tests.cpp)
    target_link_libraries(zima_cpp_fem_operations_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_fem_operations_tests COMMAND zima_cpp_fem_operations_tests)
    add_executable(zima_cpp_fem_condition_tests tests/fem_condition_tests.cpp)
    target_link_libraries(zima_cpp_fem_condition_tests PRIVATE zima_workspace TKTopAlgo)
    add_test(NAME zima_cpp_fem_condition_tests COMMAND zima_cpp_fem_condition_tests)
    if(ZIMA_ENABLE_FEM_MESHER)
        add_executable(zima_tunnel_flow_tests tests/tunnel_flow_tests.cpp
            app/tunnel_air_mesh.cpp app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp)
        target_include_directories(zima_tunnel_flow_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_tunnel_flow_tests PRIVATE zima_wind_tunnel zima_workspace zima_airfoil_mesh
            "${ZIMA_GMSH_LIBRARY}" TKTopAlgo TKPrim TKBRep TKernel TKMath)
        add_test(NAME zima_tunnel_flow_tests COMMAND zima_tunnel_flow_tests)
        add_executable(zima_cpp_fem_shaft_tests tests/fem_shaft_tests.cpp
            app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_linear_statics.cpp)
        target_include_directories(zima_cpp_fem_shaft_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_cpp_fem_shaft_tests PRIVATE zima_workspace "${ZIMA_GMSH_LIBRARY}" TKTopAlgo)
        add_test(NAME zima_cpp_fem_shaft_tests COMMAND zima_cpp_fem_shaft_tests)
        add_executable(zima_cpp_fem_mesh_domains_tests tests/fem_mesh_domains_tests.cpp app/fem_mesh_domains.cpp)
        target_link_libraries(zima_cpp_fem_mesh_domains_tests PRIVATE zima_workspace)
        add_test(NAME zima_cpp_fem_mesh_domains_tests COMMAND zima_cpp_fem_mesh_domains_tests)
        add_executable(zima_cpp_fem_assembly_mesh_tests tests/fem_assembly_mesh_tests.cpp
            app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_linear_statics.cpp)
        target_include_directories(zima_cpp_fem_assembly_mesh_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_cpp_fem_assembly_mesh_tests PRIVATE zima_workspace "${ZIMA_GMSH_LIBRARY}" TKTopAlgo)
        add_test(NAME zima_cpp_fem_assembly_mesh_tests COMMAND zima_cpp_fem_assembly_mesh_tests)
        add_executable(zima_cpp_fem_assembly_calculation_tests tests/fem_assembly_calculation_tests.cpp
            app/fem_assembly_calculation.cpp app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_linear_statics.cpp app/fem_probe.cpp)
        target_include_directories(zima_cpp_fem_assembly_calculation_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_cpp_fem_assembly_calculation_tests PRIVATE zima_workspace "${ZIMA_GMSH_LIBRARY}" TKTopAlgo)
        add_test(NAME zima_cpp_fem_assembly_calculation_tests COMMAND zima_cpp_fem_assembly_calculation_tests)
        add_executable(zima_cpp_fem_material_tests tests/fem_material_tests.cpp app/fem_linear_statics.cpp)
        target_link_libraries(zima_cpp_fem_material_tests PRIVATE zima_workspace)
        add_test(NAME zima_cpp_fem_material_tests COMMAND zima_cpp_fem_material_tests)
        add_executable(zima_cpp_fem_pressure_tests tests/fem_pressure_tests.cpp
            app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_linear_statics.cpp)
        target_include_directories(zima_cpp_fem_pressure_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_cpp_fem_pressure_tests PRIVATE zima_workspace "${ZIMA_GMSH_LIBRARY}" TKTopAlgo)
        add_test(NAME zima_cpp_fem_pressure_tests COMMAND zima_cpp_fem_pressure_tests)
        foreach(example IN ITEMS 08-WANKEL 09-WANKEL-GEARED)
            add_test(NAME zima_cpp_fem_rotor_${example} COMMAND zima_cpp_fem_pressure_tests
                --rotor "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/${example}/Rotor.prtz")
        endforeach()
        add_executable(zima_cpp_fem_thermal_tests tests/fem_thermal_tests.cpp
            app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_thermal.cpp app/fem_probe.cpp app/fem_linear_statics.cpp)
        target_include_directories(zima_cpp_fem_thermal_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_cpp_fem_thermal_tests PRIVATE zima_workspace "${ZIMA_GMSH_LIBRARY}" TKTopAlgo)
        add_test(NAME zima_cpp_fem_thermal_tests COMMAND zima_cpp_fem_thermal_tests)
    endif()
    add_executable(zima_cpp_body_scale_tests tests/body_scale_tests.cpp)
    add_executable(zima_cpp_inserted_stock_tests tests/inserted_stock_tests.cpp)
    target_link_libraries(zima_cpp_inserted_stock_tests PRIVATE zima_workspace TKBRep TKTopAlgo)
    if(ZIMA_ENABLE_FEM_MESHER)
        target_sources(zima_cpp_inserted_stock_tests PRIVATE app/fem_volume_mesh.cpp app/fem_mesh_domains.cpp app/fem_assembly_calculation.cpp app/fem_linear_statics.cpp)
        target_include_directories(zima_cpp_inserted_stock_tests PRIVATE "${ZIMA_GMSH_INCLUDE_DIR}")
        target_link_libraries(zima_cpp_inserted_stock_tests PRIVATE "${ZIMA_GMSH_LIBRARY}")
        target_compile_definitions(zima_cpp_inserted_stock_tests PRIVATE ZIMA_ENABLE_FEM_MESHER=1)
    endif()
    add_test(NAME zima_cpp_inserted_stock_tests COMMAND zima_cpp_inserted_stock_tests "${CMAKE_CURRENT_SOURCE_DIR}/../examples/fem")

    add_executable(zima_cpp_body_link_tests tests/body_link_tests.cpp)
    target_link_libraries(zima_cpp_body_link_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_body_link_tests COMMAND zima_cpp_body_link_tests)
    add_executable(zima_catalogue_parameters EXCLUDE_FROM_ALL tools/catalogue_parameters.cpp)
    target_link_libraries(zima_catalogue_parameters PRIVATE zima_workspace zima_kernel_occt Qt6::Core)
    add_executable(zima_engineering_families EXCLUDE_FROM_ALL tools/engineering_families.cpp)
    target_link_libraries(zima_engineering_families PRIVATE zima_workspace zima_kernel_occt TKTopAlgo)
    add_executable(zima_refresh_start_templates EXCLUDE_FROM_ALL tools/refresh_start_templates.cpp)
    target_compile_options(zima_refresh_start_templates PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/bigobj>)
    add_executable(zima_create_cam_library EXCLUDE_FROM_ALL tools/create_cam_library.cpp)
    target_link_libraries(zima_create_cam_library PRIVATE zima_command_host)
    add_executable(zima_create_fan_example tools/create_fan_example.cpp)
    add_executable(zima_create_command_examples tools/create_command_examples.cpp)
    add_executable(zima_create_spring_examples tools/create_spring_examples.cpp)
    target_link_libraries(zima_create_spring_examples PRIVATE zima_workspace TKTopAlgo)
    target_link_libraries(zima_create_command_examples PRIVATE zima_workspace zima_viewer TKTopAlgo)
    add_test(NAME zima_command_examples_native COMMAND zima_create_command_examples "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/02-COMMANDS" --verify)
    add_test(NAME zima_fillet_example_native COMMAND zima_create_command_examples "${CMAKE_SOURCE_DIR}/../www/0300-documentation/command-fillet" --verify)
    set_tests_properties(zima_command_examples_native zima_fillet_example_native PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    target_link_libraries(zima_create_fan_example PRIVATE zima_command_host zima_viewer TKTopAlgo TKBool)
    set_target_properties(zima_create_fan_example PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/example-runtime")
    add_test(NAME zima_work_examples_native COMMAND zima_create_fan_example "${CMAKE_SOURCE_DIR}/../www/0300-documentation/work-examples/01-FAN" --verify)
    set_tests_properties(zima_work_examples_native PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 300)
    add_executable(zima_title_block_family_tool tools/title_block_family_tool.cpp)
    add_executable(zima_refresh_symbol_anchor_asset tools/refresh_symbol_anchor_asset.cpp)
    target_link_libraries(zima_refresh_symbol_anchor_asset PRIVATE zima_workspace)
    target_link_libraries(zima_title_block_family_tool PRIVATE zima_workspace)
    add_test(NAME zima_cpp_title_block_family_tests COMMAND zima_title_block_family_tool --verify)
    set_tests_properties(zima_cpp_title_block_family_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_refresh_start_templates PRIVATE zima_workspace zima_kernel_occt TKBool TKTopAlgo)
    target_link_libraries(zima_cpp_body_scale_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_body_scale_tests COMMAND zima_cpp_body_scale_tests)
    target_link_libraries(zima_cpp_family_table_tests PRIVATE zima_command_host zima_assembly_mechanisms)
    add_test(NAME zima_cpp_family_table_tests COMMAND zima_cpp_family_table_tests)
    set_tests_properties(zima_cpp_family_table_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_exact_unit_conversion_tests tests/exact_unit_conversion_tests.cpp)
    target_link_libraries(zima_cpp_exact_unit_conversion_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_exact_unit_conversion_tests COMMAND zima_cpp_exact_unit_conversion_tests)
    add_executable(zima_cpp_route_span_tests research/route_span_tests.cpp)
    target_link_libraries(zima_cpp_route_span_tests PRIVATE TKernel TKMath)
    add_test(NAME zima_cpp_route_span_tests COMMAND zima_cpp_route_span_tests)

    add_executable(zima_cpp_screw_flight_tests tests/screw_flight_tests.cpp)
    target_link_libraries(zima_cpp_screw_flight_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_screw_flight_tests COMMAND zima_cpp_screw_flight_tests)
    add_executable(zima_cpp_component_input_tests tests/component_input_tests.cpp)
    target_link_libraries(zima_cpp_component_input_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_component_input_tests COMMAND zima_cpp_component_input_tests)

    add_executable(zima_cpp_relation_program_tests tests/relation_program_tests.cpp)
    add_executable(zima_cpp_relation_dimension_order_tests tests/relation_dimension_order_tests.cpp)
    target_link_libraries(zima_cpp_relation_dimension_order_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_relation_dimension_order_tests COMMAND zima_cpp_relation_dimension_order_tests)
    target_link_libraries(zima_cpp_relation_program_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_relation_program_tests COMMAND zima_cpp_relation_program_tests)
    add_executable(zima_cpp_pattern_dimension_tests tests/pattern_dimension_tests.cpp)
    target_link_libraries(zima_cpp_pattern_dimension_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_pattern_dimension_tests COMMAND zima_cpp_pattern_dimension_tests)

    add_executable(zima_cpp_engineering_metadata_command_tests tests/engineering_metadata_command_tests.cpp)
    target_link_libraries(zima_cpp_engineering_metadata_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_engineering_metadata_command_tests COMMAND zima_cpp_engineering_metadata_command_tests)
    set_tests_properties(zima_cpp_engineering_metadata_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_named_view_command_tests tests/named_view_command_tests.cpp)
    target_link_libraries(zima_cpp_named_view_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_named_view_command_tests COMMAND zima_cpp_named_view_command_tests)
    set_tests_properties(zima_cpp_named_view_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_metadata_command_tests tests/metadata_command_tests.cpp)
    # The native I/O probes included by this test call the OCCT shape and
    # Boolean APIs directly; declare those non-transitive dependencies.
    target_link_libraries(zima_cpp_metadata_command_tests PRIVATE
        zima_command_host zima_kernel_occt TKBO TKBool TKTopAlgo TKShHealing TKBRep)
    add_test(NAME zima_cpp_metadata_command_tests COMMAND zima_cpp_metadata_command_tests)
    set_tests_properties(zima_cpp_metadata_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_native_parameter_inspection_contract COMMAND zima_cpp_metadata_command_tests --parameter-inspection)
    set_tests_properties(zima_cpp_native_parameter_inspection_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_view_export_command_tests tests/view_export_command_tests.cpp)
    target_link_libraries(zima_cpp_view_export_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_view_export_command_tests COMMAND zima_cpp_view_export_command_tests)
    set_tests_properties(zima_cpp_view_export_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_export_command_tests tests/export_command_tests.cpp)
    target_link_libraries(zima_cpp_export_command_tests PRIVATE zima_command_host TKTopAlgo)
    add_test(NAME zima_cpp_iges_export_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_iges_export_ui_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_STYLE_OVERRIDE=Fusion;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_IGES_EXPORT_ONLY=1" TIMEOUT 90)
    add_test(NAME zima_cpp_export_command_tests COMMAND zima_cpp_export_command_tests)
    set_tests_properties(zima_cpp_export_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_assembly_import_command_tests tests/assembly_import_command_tests.cpp)
    target_link_libraries(zima_cpp_assembly_import_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_import_command_tests COMMAND zima_cpp_assembly_import_command_tests)
    set_tests_properties(zima_cpp_assembly_import_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_import_command_tests tests/import_command_tests.cpp)
    target_link_libraries(zima_cpp_import_command_tests PRIVATE zima_command_host TKDEIGES TKPrim)
    add_test(NAME zima_cpp_import_command_tests COMMAND zima_cpp_import_command_tests)
    set_tests_properties(zima_cpp_import_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_sketch_spline_command_tests tests/sketch_spline_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_spline_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_spline_command_tests COMMAND zima_cpp_sketch_spline_command_tests)
    set_tests_properties(zima_cpp_sketch_spline_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_sketch_text_command_tests tests/sketch_text_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_text_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_text_command_tests COMMAND zima_cpp_sketch_text_command_tests)
    set_tests_properties(zima_cpp_sketch_text_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_placement_drag_tests tests/placement_drag_tests.cpp)
    target_link_libraries(zima_cpp_placement_drag_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_placement_drag_tests COMMAND zima_cpp_placement_drag_tests)
    add_executable(zima_cpp_svg_profile_tests tests/svg_profile_tests.cpp)
    target_link_libraries(zima_cpp_svg_profile_tests PRIVATE zima_document_core zima_kernel_occt Qt6::Core)
    add_test(NAME zima_cpp_svg_profile_tests COMMAND zima_cpp_svg_profile_tests)
    add_executable(zima_cpp_sketch_text_geometry_tests tests/sketch_text_geometry_tests.cpp)
    target_link_libraries(zima_cpp_sketch_text_geometry_tests PRIVATE zima_document_core zima_kernel_occt Qt6::Core)
    target_compile_options(zima_cpp_sketch_text_geometry_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_sketch_text_geometry_tests COMMAND zima_cpp_sketch_text_geometry_tests)
    add_executable(zima_cpp_sketch_reference_command_tests tests/sketch_reference_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_reference_command_tests PRIVATE zima_command_host)
    # Match the native application stack for the complete reference/solver matrix.
    target_link_options(zima_cpp_sketch_reference_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_sketch_reference_command_tests COMMAND zima_cpp_sketch_reference_command_tests)
    set_tests_properties(zima_cpp_sketch_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_sketch_face_plane_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_face_plane_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_PLANE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/curve-plane-interaction-fixtures")
    add_test(NAME zima_cpp_sketch_curve_plane_ui_contract COMMAND zima-cad-cpp
        --working-directory=${CMAKE_BINARY_DIR}/curve-plane-interaction-fixtures --verify-startup)
    set_tests_properties(zima_cpp_sketch_curve_plane_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_PLANE_ONLY=1;ZIMA_VERIFY_CURVE_PLANE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" RUN_SERIAL TRUE TIMEOUT 240)
    add_test(NAME zima_cpp_sketch_axial_conic_intersection_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_axial_conic_intersection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_PLANE_ONLY=1;ZIMA_VERIFY_FACE_PLANE_AXIAL_CONIC=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_spline_intersection_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_spline_intersection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_PLANE_ONLY=1;ZIMA_VERIFY_FACE_PLANE_SINGLE=1;ZIMA_VERIFY_FACE_PLANE_SPLINE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_wing_intersection_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_wing_intersection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_PLANE_ONLY=1;ZIMA_VERIFY_FACE_PLANE_SINGLE=1;ZIMA_VERIFY_FACE_PLANE_WING=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_trimmed_intersection_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_trimmed_intersection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FACE_PLANE_ONLY=1;ZIMA_VERIFY_FACE_PLANE_SINGLE=1;ZIMA_VERIFY_FACE_PLANE_TRIMMED=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_executable(zima_cpp_sketch_intersection_reference_tests tests/sketch_intersection_reference_tests.cpp)
    target_link_libraries(zima_cpp_sketch_intersection_reference_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_sketch_intersection_reference_tests COMMAND zima_cpp_sketch_intersection_reference_tests)
    add_executable(zima_cpp_sketch_hv_view_tests tests/sketch_hv_view_tests.cpp)
    add_executable(zima_cpp_sketch_coordinate_frame_tests tests/sketch_coordinate_frame_tests.cpp)
    add_executable(zima_cpp_coordinate_parameter_tests tests/coordinate_parameter_tests.cpp)
    target_link_libraries(zima_cpp_coordinate_parameter_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_coordinate_parameter_tests COMMAND zima_cpp_coordinate_parameter_tests)
    target_link_libraries(zima_cpp_sketch_coordinate_frame_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_coordinate_frame_tests COMMAND zima_cpp_sketch_coordinate_frame_tests)
    target_link_libraries(zima_cpp_sketch_hv_view_tests PRIVATE zima_document_core zima_viewer)
    add_test(NAME zima_cpp_sketch_hv_view_tests COMMAND zima_cpp_sketch_hv_view_tests)
    add_executable(zima_cpp_coincident_reference_circle_tests tests/coincident_reference_circle_tests.cpp)
    target_link_libraries(zima_cpp_coincident_reference_circle_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_coincident_reference_circle_tests COMMAND zima_cpp_coincident_reference_circle_tests)
    add_executable(zima_cpp_sketch_dimension_command_tests tests/sketch_dimension_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_dimension_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_dimension_command_tests COMMAND zima_cpp_sketch_dimension_command_tests)
    set_tests_properties(zima_cpp_sketch_dimension_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bolt-sketch-ui-contract")
    add_test(NAME zima_cpp_bolt_sketch_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/bolt-sketch-ui-contract")
    set_tests_properties(zima_cpp_bolt_sketch_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_BOLT_SKETCH_ONLY=1;ZIMA_BOLT_SOURCE=${CMAKE_SOURCE_DIR}/../config/lib/02-ENGINEERING-TABLES/05-FASTENERS/04-SCREWS/01-HEX-HEAD/03-FULL-AB/HHS-ISO4017-M03.0x020.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(zima_cpp_sketch_relation_command_tests tests/sketch_relation_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_relation_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_relation_command_tests COMMAND zima_cpp_sketch_relation_command_tests)
    set_tests_properties(zima_cpp_sketch_relation_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sketch_curve_command_tests tests/sketch_curve_command_tests.cpp)
    add_executable(zima_cpp_sketch_mirror_tangent_tests tests/sketch_mirror_tangent_tests.cpp)
    add_executable(zima_cpp_sketch_rounded_mirror_tests tests/sketch_rounded_mirror_tests.cpp)
    add_executable(zima_cpp_sketch_curve_plane_reference_tests tests/sketch_curve_plane_reference_tests.cpp)
    target_link_libraries(zima_cpp_sketch_curve_plane_reference_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_sketch_curve_plane_reference_tests COMMAND zima_cpp_sketch_curve_plane_reference_tests)
    set_tests_properties(zima_cpp_sketch_curve_plane_reference_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_sketch_rounded_mirror_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_sketch_rounded_mirror_tests COMMAND zima_cpp_sketch_rounded_mirror_tests)
    set_tests_properties(zima_cpp_sketch_rounded_mirror_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_sketch_mirror_tangent_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_mirror_tangent_tests COMMAND zima_cpp_sketch_mirror_tangent_tests)
    set_tests_properties(zima_cpp_sketch_mirror_tangent_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_equal_length_component_tests tests/equal_length_component_edit_tests.cpp)
    target_link_libraries(zima_cpp_equal_length_component_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_equal_length_component_tests COMMAND zima_cpp_equal_length_component_tests)
    set_tests_properties(zima_cpp_equal_length_component_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_sketch_curve_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_curve_command_tests COMMAND zima_cpp_sketch_curve_command_tests)
    set_tests_properties(zima_cpp_sketch_curve_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sketch_command_tests tests/sketch_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_command_tests COMMAND zima_cpp_sketch_command_tests)
    set_tests_properties(zima_cpp_sketch_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_reference_command_tests tests/reference_command_tests.cpp)
    target_link_libraries(zima_cpp_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_reference_command_tests COMMAND zima_cpp_reference_command_tests)
    set_tests_properties(zima_cpp_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_assembly_history_command_tests tests/assembly_history_command_tests.cpp)
    add_executable(zima_cpp_assembly_history_cursor_tests tests/assembly_history_cursor_tests.cpp)
    target_link_libraries(zima_cpp_assembly_history_cursor_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_history_cursor_tests COMMAND zima_cpp_assembly_history_cursor_tests)
    set_tests_properties(zima_cpp_assembly_history_cursor_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_assembly_history_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_history_command_tests COMMAND zima_cpp_assembly_history_command_tests)
    set_tests_properties(zima_cpp_assembly_history_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_history_command_tests tests/history_command_tests.cpp)
    target_link_libraries(zima_cpp_history_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_history_command_tests COMMAND zima_cpp_history_command_tests)
    set_tests_properties(zima_cpp_history_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_body_reference_command_tests tests/body_reference_command_tests.cpp)
    add_executable(zima_cpp_edited_placement_input_tests tests/edited_placement_input_tests.cpp)
    target_link_libraries(zima_cpp_edited_placement_input_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_edited_placement_input_tests COMMAND zima_cpp_edited_placement_input_tests)
    target_link_libraries(zima_cpp_body_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_body_reference_command_tests COMMAND zima_cpp_body_reference_command_tests)
    set_tests_properties(zima_cpp_body_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_body_command_tests tests/body_command_tests.cpp)
    target_link_libraries(zima_cpp_body_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_body_command_tests COMMAND zima_cpp_body_command_tests)
    set_tests_properties(zima_cpp_body_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_placement_reference_removal_tests tests/placement_reference_removal_tests.cpp)
    target_link_libraries(zima_cpp_placement_reference_removal_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_placement_reference_removal_tests COMMAND zima_cpp_placement_reference_removal_tests)
    set_tests_properties(zima_cpp_placement_reference_removal_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_placement_reference_assignment_tests tests/placement_reference_assignment_tests.cpp)
    target_link_libraries(zima_cpp_placement_reference_assignment_tests PRIVATE zima_ui)
    add_test(NAME zima_cpp_placement_reference_assignment_tests COMMAND zima_cpp_placement_reference_assignment_tests)
    add_test(NAME zima_cpp_cylindrical_angle_reference_tests COMMAND zima_cpp_placement_reference_assignment_tests --cylindrical-angle)
    set_tests_properties(zima_cpp_cylindrical_angle_reference_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    set_tests_properties(zima_cpp_placement_reference_assignment_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_placement_command_tests tests/placement_command_tests.cpp)
    target_link_libraries(zima_cpp_placement_command_tests PRIVATE zima_command_host)
    target_include_directories(zima_cpp_placement_command_tests PRIVATE modules/viewer/include)
    add_test(NAME zima_cpp_placement_command_tests COMMAND zima_cpp_placement_command_tests)
    set_tests_properties(zima_cpp_placement_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_construction_curve_command_tests tests/construction_curve_command_tests.cpp)
    target_link_libraries(zima_cpp_construction_curve_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_construction_curve_command_tests COMMAND zima_cpp_construction_curve_command_tests)
    set_tests_properties(zima_cpp_construction_curve_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_construction_removal_tests tests/construction_removal_tests.cpp)
    target_link_libraries(zima_cpp_construction_removal_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_construction_removal_tests COMMAND zima_cpp_construction_removal_tests)
    add_executable(zima_cpp_construction_command_tests tests/construction_command_tests.cpp)
    target_link_libraries(zima_cpp_construction_command_tests PRIVATE zima_command_host)
    target_include_directories(zima_cpp_construction_command_tests PRIVATE modules/viewer/include)
    add_test(NAME zima_cpp_construction_command_tests COMMAND zima_cpp_construction_command_tests)
    set_tests_properties(zima_cpp_construction_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_extrusion_limit_contract_tests tests/extrusion_limit_contract_tests.cpp)
    target_link_libraries(zima_cpp_extrusion_limit_contract_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_extrusion_limit_contract_tests COMMAND zima_cpp_extrusion_limit_contract_tests)
    set_tests_properties(zima_cpp_extrusion_limit_contract_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_thin_profile_contract_tests tests/thin_profile_contract_tests.cpp)
    add_executable(zima_cpp_closed_spline_extrusion_tests tests/closed_spline_extrusion_tests.cpp)
    target_link_libraries(zima_cpp_closed_spline_extrusion_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_closed_spline_extrusion_tests COMMAND zima_cpp_closed_spline_extrusion_tests)
    add_executable(zima_cpp_surface_profile_tests tests/surface_profile_tests.cpp)
    target_link_libraries(zima_cpp_surface_profile_tests PRIVATE zima_document_core zima_kernel_occt zima_drawing)
    add_test(NAME zima_cpp_surface_profile_tests COMMAND zima_cpp_surface_profile_tests)
    target_link_libraries(zima_cpp_thin_profile_contract_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_thin_profile_contract_tests COMMAND zima_cpp_thin_profile_contract_tests)
    set_tests_properties(zima_cpp_thin_profile_contract_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_derived_copy_command_tests tests/derived_copy_command_tests.cpp)
    target_link_libraries(zima_cpp_derived_copy_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_derived_copy_command_tests COMMAND zima_cpp_derived_copy_command_tests)
    set_tests_properties(zima_cpp_derived_copy_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_opening_axis_copy_contract
        COMMAND zima_cpp_derived_copy_command_tests --opening-axis-only)
    set_tests_properties(zima_cpp_opening_axis_copy_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_derived_copy_query_tests tests/derived_copy_query_tests.cpp)
    target_link_libraries(zima_cpp_derived_copy_query_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_derived_copy_query_tests COMMAND zima_cpp_derived_copy_query_tests)
    set_tests_properties(zima_cpp_derived_copy_query_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_value_lock_command_tests tests/value_lock_command_tests.cpp)
    target_link_libraries(zima_cpp_value_lock_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_value_lock_command_tests COMMAND zima_cpp_value_lock_command_tests)
    set_tests_properties(zima_cpp_value_lock_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_edge_treatment_command_tests tests/edge_treatment_command_tests.cpp)
    add_executable(zima_cpp_mech_spline_tests tests/mech_spline_tests.cpp)
    add_executable(zima_cpp_mech_gear_geometry_tests tests/mech_gear_geometry_tests.cpp)
    add_executable(zima_cpp_internal_helical_profile_tests tests/internal_helical_profile_tests.cpp)
    target_include_directories(zima_cpp_internal_helical_profile_tests PRIVATE modules/document_core/include modules/kernel_api/include)
    add_test(NAME zima_cpp_internal_helical_profile_tests COMMAND zima_cpp_internal_helical_profile_tests)
    set_tests_properties(zima_cpp_internal_helical_profile_tests PROPERTIES TIMEOUT 60 LABELS "mechanics")
    add_executable(zima_cpp_v_pulley_geometry_tests tests/v_pulley_geometry_tests.cpp)
    target_include_directories(zima_cpp_v_pulley_geometry_tests PRIVATE modules/document_core/include)
    add_test(NAME zima_cpp_v_pulley_geometry_tests COMMAND zima_cpp_v_pulley_geometry_tests)
    set_tests_properties(zima_cpp_v_pulley_geometry_tests PROPERTIES TIMEOUT 60)
    add_executable(zima_cpp_internal_gear_geometry_tests tests/internal_gear_geometry_tests.cpp)
    add_executable(zima_cpp_transmission_pitch_geometry_tests tests/transmission_pitch_geometry_tests.cpp)
    target_include_directories(zima_cpp_transmission_pitch_geometry_tests PRIVATE modules/document_core/include modules/kernel_api/include)
    add_test(NAME zima_cpp_transmission_pitch_geometry_tests COMMAND zima_cpp_transmission_pitch_geometry_tests)
    set_tests_properties(zima_cpp_transmission_pitch_geometry_tests PROPERTIES TIMEOUT 60)
    add_executable(zima_cpp_bevel_gear_geometry_tests tests/bevel_gear_geometry_tests.cpp)
    target_include_directories(zima_cpp_bevel_gear_geometry_tests PRIVATE modules/document_core/include modules/kernel_api/include)
    add_test(NAME zima_cpp_bevel_gear_geometry_tests COMMAND zima_cpp_bevel_gear_geometry_tests)
    set_tests_properties(zima_cpp_bevel_gear_geometry_tests PROPERTIES TIMEOUT 60)
    add_executable(zima_cpp_worm_gear_geometry_tests tests/worm_gear_geometry_tests.cpp)
    target_include_directories(zima_cpp_worm_gear_geometry_tests PRIVATE modules/document_core/include modules/kernel_api/include)
    add_test(NAME zima_cpp_worm_gear_geometry_tests COMMAND zima_cpp_worm_gear_geometry_tests)
    set_tests_properties(zima_cpp_worm_gear_geometry_tests PROPERTIES TIMEOUT 180)
    add_executable(zima_cpp_hypoid_gear_geometry_tests tests/hypoid_gear_geometry_tests.cpp)
    add_executable(zima_cpp_cnc_herringbone_geometry_tests tests/cnc_herringbone_geometry_tests.cpp)
    target_include_directories(zima_cpp_cnc_herringbone_geometry_tests PRIVATE modules/kernel_api/include)
    add_test(NAME zima_cpp_cnc_herringbone_geometry_tests COMMAND zima_cpp_cnc_herringbone_geometry_tests)
    set_tests_properties(zima_cpp_cnc_herringbone_geometry_tests PROPERTIES TIMEOUT 300 LABELS "mechanics")
    add_executable(zima_cpp_cnc_herringbone_kernel_tests tests/cnc_herringbone_kernel_tests.cpp)
    target_link_libraries(zima_cpp_cnc_herringbone_kernel_tests PRIVATE zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_cnc_herringbone_kernel_tests COMMAND zima_cpp_cnc_herringbone_kernel_tests)
    add_test(NAME zima_cpp_cnc_herringbone_short_tests COMMAND zima_cpp_cnc_herringbone_kernel_tests --short)
    add_test(NAME zima_cpp_cnc_herringbone_wheel_tests COMMAND zima_cpp_cnc_herringbone_kernel_tests --wheel)
    set_tests_properties(zima_cpp_cnc_herringbone_kernel_tests zima_cpp_cnc_herringbone_wheel_tests PROPERTIES FIXTURES_SETUP cnc_herringbone_pair)
    set_tests_properties(zima_cpp_cnc_herringbone_kernel_tests PROPERTIES FIXTURES_SETUP "cnc_herringbone_pair;cnc_herringbone_wide")
    add_executable(zima_cpp_cnc_herringbone_pair_tests tests/cnc_herringbone_pair_tests.cpp)
    target_link_libraries(zima_cpp_cnc_herringbone_pair_tests PRIVATE zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_cnc_herringbone_pair_tests COMMAND zima_cpp_cnc_herringbone_pair_tests)
    add_test(NAME zima_cpp_cnc_herringbone_adjacent_tests COMMAND zima_cpp_cnc_herringbone_pair_tests --adjacent)
    set_tests_properties(zima_cpp_cnc_herringbone_pair_tests zima_cpp_cnc_herringbone_adjacent_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 1800 RUN_SERIAL TRUE FIXTURES_REQUIRED cnc_herringbone_pair LABELS "mechanics")
    set_tests_properties(zima_cpp_cnc_herringbone_kernel_tests zima_cpp_cnc_herringbone_short_tests zima_cpp_cnc_herringbone_wheel_tests
        PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 1200 RUN_SERIAL TRUE LABELS "mechanics")
    set_tests_properties(zima_cpp_cnc_herringbone_short_tests PROPERTIES FIXTURES_SETUP cnc_herringbone_short)
    add_executable(zima_cpp_spline_span_properties_tests tests/spline_span_properties_tests.cpp)
    target_link_libraries(zima_cpp_spline_span_properties_tests PRIVATE zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_spline_span_properties_tests COMMAND zima_cpp_spline_span_properties_tests)
    set_tests_properties(zima_cpp_spline_span_properties_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        TIMEOUT 1800 RUN_SERIAL TRUE FIXTURES_REQUIRED "cnc_herringbone_wide;cnc_herringbone_short" LABELS "mechanics")
    target_include_directories(zima_cpp_hypoid_gear_geometry_tests PRIVATE modules/kernel_api/include)
    add_test(NAME zima_cpp_hypoid_gear_geometry_tests COMMAND zima_cpp_hypoid_gear_geometry_tests)
    set_tests_properties(zima_cpp_hypoid_gear_geometry_tests PROPERTIES TIMEOUT 180)
    add_executable(zima_cpp_face_milled_gear_kernel_tests tests/face_milled_gear_kernel_tests.cpp)
    target_link_libraries(zima_cpp_face_milled_gear_kernel_tests PRIVATE zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_hypoid_solid_tests COMMAND zima_cpp_face_milled_gear_kernel_tests --hypoid)
    add_test(NAME zima_cpp_spiral_bevel_solid_tests COMMAND zima_cpp_face_milled_gear_kernel_tests --bevel)
    add_test(NAME zima_cpp_face_milled_zero_corner_tests COMMAND zima_cpp_face_milled_gear_kernel_tests --zero-corner)
    set_tests_properties(zima_cpp_face_milled_zero_corner_tests PROPERTIES TIMEOUT 1800 RUN_SERIAL TRUE LABELS "mechanics")
    set_tests_properties(zima_cpp_hypoid_solid_tests zima_cpp_spiral_bevel_solid_tests PROPERTIES TIMEOUT 1800 RUN_SERIAL TRUE LABELS "mechanics")
    add_executable(zima_cpp_worm_section_tests tests/worm_section_tests.cpp)
    target_link_libraries(zima_cpp_worm_section_tests PRIVATE zima_workspace TKTopAlgo)
    add_test(NAME zima_cpp_worm_section_tests COMMAND zima_cpp_worm_section_tests)
    set_tests_properties(zima_cpp_worm_section_tests PROPERTIES TIMEOUT 60)
    add_executable(zima_cpp_worm_native_tests tests/worm_native_tests.cpp)
    target_link_libraries(zima_cpp_worm_native_tests PRIVATE zima_workspace TKTopAlgo)
    add_test(NAME zima_cpp_worm_native_tests COMMAND zima_cpp_worm_native_tests)
    set_tests_properties(zima_cpp_worm_native_tests PROPERTIES TIMEOUT 600)
    add_test(NAME zima_cpp_worm_wheel_definition_tests COMMAND zima_cpp_worm_native_tests --wheel-definition)
    set_tests_properties(zima_cpp_worm_wheel_definition_tests PROPERTIES TIMEOUT 30)
    add_test(NAME zima_cpp_worm_wheel_native_tests COMMAND zima_cpp_worm_native_tests --wheel)
    set_tests_properties(zima_cpp_worm_wheel_native_tests PROPERTIES TIMEOUT 1800 RUN_SERIAL TRUE LABELS "mechanics")
    target_include_directories(zima_cpp_internal_gear_geometry_tests PRIVATE modules/document_core/include modules/kernel_api/include)
    add_test(NAME zima_cpp_internal_gear_geometry_tests COMMAND zima_cpp_internal_gear_geometry_tests)
    set_tests_properties(zima_cpp_internal_gear_geometry_tests PROPERTIES TIMEOUT 60)
    add_executable(zima_cpp_bounded_screw_surface_tests research/bounded_screw_surface_tests.cpp)
    target_link_libraries(zima_cpp_bounded_screw_surface_tests PRIVATE TKG3d TKMath TKernel)
    add_test(NAME zima_cpp_bounded_screw_surface_tests COMMAND zima_cpp_bounded_screw_surface_tests)
    set_tests_properties(zima_cpp_bounded_screw_surface_tests PROPERTIES TIMEOUT 60)
    target_link_libraries(zima_cpp_mech_gear_geometry_tests PRIVATE zima_workspace TKTopAlgo)
    target_link_options(zima_cpp_mech_gear_geometry_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_mech_gear_geometry_tests COMMAND zima_cpp_mech_gear_geometry_tests)
    add_test(NAME zima_cpp_mech_gear_rotation_axis_tests COMMAND zima_cpp_mech_gear_geometry_tests --rotation-axis)
    add_test(NAME zima_cpp_mech_gear_compound_tests COMMAND zima_cpp_mech_gear_geometry_tests --compound)
    add_test(NAME zima_cpp_mech_gear_helical_tests COMMAND zima_cpp_mech_gear_geometry_tests --helical)
    add_test(NAME zima_cpp_mech_gear_herringbone_tests COMMAND zima_cpp_mech_gear_geometry_tests --herringbone)
    add_test(NAME zima_cpp_mech_gear_herringbone_draft_tests COMMAND zima_cpp_mech_gear_geometry_tests --herringbone-drafts)
    set_tests_properties(zima_cpp_mech_gear_herringbone_draft_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_herringbone_groove_tests COMMAND zima_cpp_mech_gear_geometry_tests --herringbone-groove)
    set_tests_properties(zima_cpp_mech_gear_herringbone_groove_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_herringbone_pair_tests COMMAND zima_cpp_mech_gear_geometry_tests --herringbone-pair)
    set_tests_properties(zima_cpp_mech_gear_herringbone_pair_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 LABELS "mechanics")
    add_test(NAME zima_cpp_face_milled_draft_tests COMMAND zima_cpp_mech_gear_geometry_tests --face-milled-drafts)
    add_test(NAME zima_cpp_face_milled_bevel_native_tests COMMAND zima_cpp_mech_gear_geometry_tests --face-milled-bevel)
    add_test(NAME zima_cpp_face_milled_hypoid_native_tests COMMAND zima_cpp_mech_gear_geometry_tests --face-milled-hypoid)
    add_test(NAME zima_cpp_face_milled_pair_tests COMMAND zima_cpp_mech_gear_geometry_tests --face-milled-pairs)
    set_tests_properties(zima_cpp_face_milled_draft_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 LABELS "mechanics")
    set_tests_properties(zima_cpp_face_milled_bevel_native_tests zima_cpp_face_milled_hypoid_native_tests zima_cpp_face_milled_pair_tests
        PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 1800 RUN_SERIAL TRUE LABELS "mechanics")
    set_tests_properties(zima_cpp_face_milled_bevel_native_tests PROPERTIES FIXTURES_SETUP face_milled_bevel)
    set_tests_properties(zima_cpp_face_milled_hypoid_native_tests PROPERTIES FIXTURES_SETUP face_milled_hypoid)
    set_tests_properties(zima_cpp_face_milled_pair_tests PROPERTIES FIXTURES_REQUIRED "face_milled_bevel;face_milled_hypoid")
    add_test(NAME zima_cpp_mech_sprocket_tests COMMAND zima_cpp_mech_gear_geometry_tests --sprocket)
    set_tests_properties(zima_cpp_mech_sprocket_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mechanics;mandatory")
    add_test(NAME zima_cpp_mech_gear_rack_tests COMMAND zima_cpp_mech_gear_geometry_tests --rack)
    add_test(NAME zima_cpp_mech_gear_rack_pair_tests COMMAND zima_cpp_mech_gear_geometry_tests --rack-pair)
    set_tests_properties(zima_cpp_mech_gear_rack_pair_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 300 LABELS "mechanics")
    set_tests_properties(zima_cpp_mech_gear_rack_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 300 LABELS "mechanics")
    set_tests_properties(zima_cpp_mech_gear_herringbone_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_internal_tests COMMAND zima_cpp_mech_gear_geometry_tests --internal)
    add_test(NAME zima_cpp_mech_gear_internal_helical_tests COMMAND zima_cpp_mech_gear_geometry_tests --internal-helical)
    set_tests_properties(zima_cpp_mech_gear_internal_helical_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_bevel_tests COMMAND zima_cpp_mech_gear_geometry_tests --bevel)
    add_test(NAME zima_cpp_mech_gear_tooth_point_tests COMMAND zima_cpp_mech_gear_geometry_tests --tooth-point)
    set_tests_properties(zima_cpp_mech_gear_tooth_point_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 RUN_SERIAL TRUE LABELS "mechanics")
    set_tests_properties(zima_cpp_mech_gear_bevel_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_bevel_pitch_tests COMMAND zima_cpp_mech_gear_geometry_tests --bevel-pitch)
    set_tests_properties(zima_cpp_mech_gear_bevel_pitch_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 60 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_bevel_pair_tests COMMAND zima_cpp_mech_gear_geometry_tests --bevel-pair)
    set_tests_properties(zima_cpp_mech_gear_bevel_pair_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600 LABELS "mechanics")
    set_tests_properties(zima_cpp_mech_gear_internal_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600 LABELS "mechanics")
    add_test(NAME zima_cpp_mech_gear_internal_pair_tests COMMAND zima_cpp_mech_gear_geometry_tests --internal-pair)
    add_test(NAME zima_cpp_mech_gear_internal_helical_pair_tests COMMAND zima_cpp_mech_gear_geometry_tests --internal-helical-pair)
    set_tests_properties(zima_cpp_mech_gear_internal_helical_pair_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 LABELS "mechanics")
    set_tests_properties(zima_cpp_mech_gear_internal_pair_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600 LABELS "mechanics")
    set_tests_properties(zima_cpp_mech_gear_helical_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600)
    set_tests_properties(zima_cpp_mech_gear_compound_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240)
    set_tests_properties(zima_cpp_mech_gear_geometry_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240)
    target_link_libraries(zima_cpp_mech_spline_tests PRIVATE zima_workspace TKTopAlgo)
    target_link_options(zima_cpp_mech_spline_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_mech_spline_tests COMMAND zima_cpp_mech_spline_tests)
    set_tests_properties(zima_cpp_mech_spline_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_thin_feature_wire_tests tests/thin_feature_wire_tests.cpp)
    target_link_libraries(zima_cpp_thin_feature_wire_tests PRIVATE
        zima_workspace zima_edge_treatment_preview Qt6::Core)
    add_test(NAME zima_cpp_thin_feature_wire_tests COMMAND zima_cpp_thin_feature_wire_tests)
    set_tests_properties(zima_cpp_thin_feature_wire_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_edge_treatment_wire_tests COMMAND zima_cpp_thin_feature_wire_tests --edge-treatment-wire)
    set_tests_properties(zima_cpp_edge_treatment_wire_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;modeling;topology")
    add_test(NAME zima_cpp_sketch_profile_wire_tests COMMAND zima_cpp_thin_feature_wire_tests --sketch-profile-wire)
    set_tests_properties(zima_cpp_sketch_profile_wire_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_edge_treatment_command_tests PRIVATE zima_command_host zima_edge_treatment_preview TKTopAlgo TKGeomAlgo)
    target_link_options(zima_cpp_edge_treatment_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_edge_treatment_command_tests COMMAND zima_cpp_edge_treatment_command_tests)
    set_tests_properties(zima_cpp_edge_treatment_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;modeling;topology")
    set_tests_properties(zima_cpp_edge_treatment_command_tests PROPERTIES FIXTURES_SETUP two_sided_treatment_models)
    foreach(side_mode IN ITEMS 1 2)
        add_test(NAME zima_cpp_two_sided_face_selection_${side_mode}_contract
            COMMAND zima-cad-cpp --verify-startup --working-directory "${CMAKE_CURRENT_BINARY_DIR}/two-sided-face-${side_mode}")
        set_tests_properties(zima_cpp_two_sided_face_selection_${side_mode}_contract PROPERTIES
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE
            FIXTURES_REQUIRED two_sided_treatment_models LABELS "mandatory;modeling;topology"
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1;ZIMA_VERIFY_MERGED_FACE_MODEL=${CMAKE_SOURCE_DIR}/../build/two-sided-support-${side_mode}-upper.prtz")
    endforeach()

    add_executable(zima_cpp_boolean_split_edge_tests tests/boolean_split_edge_tests.cpp)
    add_executable(zima_cpp_unification_probe_tests tests/unification_probe_tests.cpp)
    target_link_libraries(zima_cpp_unification_probe_tests PRIVATE zima_workspace TKTopAlgo)
    add_test(NAME zima_cpp_unification_probe_tests COMMAND zima_cpp_unification_probe_tests)
    add_executable(zima_cpp_author_gear_mechanisms EXCLUDE_FROM_ALL ../tools/verification/author_gear_mechanisms.cpp)
    target_link_libraries(zima_cpp_author_gear_mechanisms PRIVATE zima_workspace zima_assembly_motion_view TKTopAlgo)
    target_link_libraries(zima_cpp_boolean_split_edge_tests PRIVATE zima_command_host TKTopAlgo)
    add_test(NAME zima_cpp_boolean_split_edge_tests COMMAND zima_cpp_boolean_split_edge_tests)
    set_tests_properties(zima_cpp_boolean_split_edge_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_boolean_part_fragment_tests COMMAND zima_cpp_boolean_split_edge_tests --part-only)
    set_tests_properties(zima_cpp_boolean_part_fragment_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_boolean_form_tests COMMAND zima_cpp_boolean_split_edge_tests --form-only)
    set_tests_properties(zima_cpp_boolean_form_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)

    add_executable(zima_cpp_edge_treatment_query_tests tests/edge_treatment_query_tests.cpp)
    target_link_libraries(zima_cpp_edge_treatment_query_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_edge_treatment_query_tests COMMAND zima_cpp_edge_treatment_query_tests)
    set_tests_properties(zima_cpp_edge_treatment_query_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_tangent_edge_route_tests tests/tangent_edge_route_tests.cpp)
    target_link_libraries(zima_cpp_tangent_edge_route_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_tangent_edge_route_tests COMMAND zima_cpp_tangent_edge_route_tests)

    add_executable(zima_cpp_shell_command_tests tests/shell_command_tests.cpp)
    add_executable(zima_cpp_shell_identity_tests tests/shell_identity_tests.cpp)
    target_link_libraries(zima_cpp_shell_identity_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_shell_identity_tests COMMAND zima_cpp_shell_identity_tests)
    target_link_libraries(zima_cpp_shell_command_tests PRIVATE zima_command_host)
    if(MSVC)
        # Native infill round trips keep source and reloaded Body histories live.
        target_link_options(zima_cpp_shell_command_tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME zima_cpp_shell_command_tests COMMAND zima_cpp_shell_command_tests)
    set_tests_properties(zima_cpp_shell_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_drill_point_command_tests tests/drill_point_command_tests.cpp)
    target_link_libraries(zima_cpp_drill_point_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drill_point_command_tests COMMAND zima_cpp_drill_point_command_tests)
    set_tests_properties(zima_cpp_drill_point_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_shaft_thread_command_tests tests/shaft_thread_command_tests.cpp)
    target_link_libraries(zima_cpp_shaft_thread_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_shaft_thread_command_tests COMMAND zima_cpp_shaft_thread_command_tests)
    set_tests_properties(zima_cpp_shaft_thread_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_section_sketch_command_tests tests/section_sketch_command_tests.cpp)
    target_link_libraries(zima_cpp_section_sketch_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_section_sketch_command_tests COMMAND zima_cpp_section_sketch_command_tests)
    set_tests_properties(zima_cpp_section_sketch_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_section_property_command_tests tests/section_property_command_tests.cpp)
    target_link_libraries(zima_cpp_section_property_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_section_property_command_tests COMMAND zima_cpp_section_property_command_tests)
    set_tests_properties(zima_cpp_section_property_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_measurement_edit_command_tests tests/measurement_edit_command_tests.cpp)
    add_executable(zima_cpp_body_properties_tests tests/body_properties_tests.cpp)
    add_executable(zima_cpp_drawing_balloon_tests tests/drawing_balloon_tests.cpp)
    target_link_libraries(zima_cpp_drawing_balloon_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drawing_balloon_tests COMMAND zima_cpp_drawing_balloon_tests)
    set_tests_properties(zima_cpp_drawing_balloon_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_body_properties_tests PRIVATE zima_command_host TKTopAlgo)
    add_test(NAME zima_cpp_body_properties_tests COMMAND zima_cpp_body_properties_tests)
    set_tests_properties(zima_cpp_body_properties_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_measurement_edit_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_measurement_edit_command_tests COMMAND zima_cpp_measurement_edit_command_tests)
    set_tests_properties(zima_cpp_measurement_edit_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_measurement_command_tests tests/measurement_command_tests.cpp)
    target_link_libraries(zima_cpp_measurement_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_measurement_command_tests COMMAND zima_cpp_measurement_command_tests)
    set_tests_properties(zima_cpp_measurement_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_section_reference_command_tests tests/section_reference_command_tests.cpp)
    target_link_libraries(zima_cpp_section_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_section_reference_command_tests COMMAND zima_cpp_section_reference_command_tests)
    set_tests_properties(zima_cpp_section_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_section_command_tests tests/section_command_tests.cpp)
    target_link_libraries(zima_cpp_section_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_section_command_tests COMMAND zima_cpp_section_command_tests)
    set_tests_properties(zima_cpp_section_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_appearance_command_tests tests/appearance_command_tests.cpp)
    target_link_libraries(zima_cpp_appearance_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_appearance_command_tests COMMAND zima_cpp_appearance_command_tests)
    set_tests_properties(zima_cpp_appearance_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_hole_target_command_tests tests/hole_target_command_tests.cpp)
    target_link_libraries(zima_cpp_hole_target_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_hole_target_command_tests COMMAND zima_cpp_hole_target_command_tests)
    set_tests_properties(zima_cpp_hole_target_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_hole_command_tests tests/hole_command_tests.cpp)
    target_link_libraries(zima_cpp_hole_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_hole_command_tests COMMAND zima_cpp_hole_command_tests)
    set_tests_properties(zima_cpp_hole_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_opening_target_command_tests tests/opening_target_command_tests.cpp)
    target_link_libraries(zima_cpp_opening_target_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_opening_target_command_tests COMMAND zima_cpp_opening_target_command_tests)
    set_tests_properties(zima_cpp_opening_target_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_opening_component_command_tests tests/opening_component_command_tests.cpp)
    target_link_libraries(zima_cpp_opening_component_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_opening_component_command_tests COMMAND zima_cpp_opening_component_command_tests)
    set_tests_properties(zima_cpp_opening_component_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_opening_command_tests tests/opening_command_tests.cpp)
    target_link_libraries(zima_cpp_opening_command_tests PRIVATE zima_command_host)
    target_link_options(zima_cpp_opening_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_opening_command_tests COMMAND zima_cpp_opening_command_tests)
    set_tests_properties(zima_cpp_opening_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_modeled_thread_command_tests tests/modeled_thread_command_tests.cpp)
    target_link_libraries(zima_cpp_modeled_thread_command_tests PRIVATE zima_command_host)
    target_compile_options(zima_cpp_modeled_thread_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    target_link_options(zima_cpp_modeled_thread_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_modeled_thread_command_tests COMMAND zima_cpp_modeled_thread_command_tests)
    set_tests_properties(zima_cpp_modeled_thread_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 RUN_SERIAL TRUE LABELS "mechanics;compatibility")

    add_executable(zima_cpp_thread_catalog_tests tests/thread_catalog_tests.cpp)
    target_link_libraries(zima_cpp_thread_catalog_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_thread_catalog_tests COMMAND zima_cpp_thread_catalog_tests)

    add_executable(zima_cpp_sweep_command_tests tests/sweep_command_tests.cpp)
    target_link_libraries(zima_cpp_sweep_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sweep_command_tests COMMAND zima_cpp_sweep_command_tests)
    set_tests_properties(zima_cpp_sweep_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_sweep_route_conversion_tests COMMAND zima_cpp_sweep_command_tests --route-conversion)
    set_tests_properties(zima_cpp_sweep_route_conversion_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_assembly_curve_features_tests tests/assembly_curve_features_tests.cpp)
    target_link_libraries(zima_cpp_assembly_curve_features_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_curve_features_tests COMMAND zima_cpp_assembly_curve_features_tests "${CMAKE_CURRENT_BINARY_DIR}/assembly-curve-features")
    set_tests_properties(zima_cpp_assembly_curve_features_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." FIXTURES_SETUP assembly_curve_fixture)
    add_executable(zima_cpp_assembly_cut_history_tests tests/assembly_cut_history_tests.cpp)
    target_link_libraries(zima_cpp_assembly_cut_history_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_cut_history_tests COMMAND zima_cpp_assembly_cut_history_tests)
    set_tests_properties(zima_cpp_assembly_cut_history_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_assembly_profile_command_tests tests/assembly_profile_command_tests.cpp)
    target_link_libraries(zima_cpp_assembly_profile_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_profile_command_tests COMMAND zima_cpp_assembly_profile_command_tests)
    set_tests_properties(zima_cpp_assembly_profile_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_profile_sketch_command_tests tests/profile_sketch_command_tests.cpp)
    target_link_libraries(zima_cpp_profile_sketch_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_profile_sketch_command_tests COMMAND zima_cpp_profile_sketch_command_tests)
    set_tests_properties(zima_cpp_profile_sketch_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_profile_command_tests tests/profile_command_tests.cpp)
    target_link_libraries(zima_cpp_profile_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_imported_datum_command_contract COMMAND zima_cpp_profile_command_tests
        --imported-datums "${CMAKE_SOURCE_DIR}/../Projects/test/import-feature-frame/imported-body-preview.prtz")
    set_tests_properties(zima_cpp_imported_datum_command_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180
        FIXTURES_REQUIRED zima_imported_datum_source)
    add_test(NAME zima_cpp_profile_command_tests COMMAND zima_cpp_profile_command_tests)
    add_test(NAME zima_cpp_profile_feature_type_transition_contract
        COMMAND zima_cpp_profile_command_tests --feature-type-transition)
    set_tests_properties(zima_cpp_profile_feature_type_transition_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_profile_public_naming_contract COMMAND zima_cpp_profile_command_tests --public-naming)
    set_tests_properties(zima_cpp_profile_public_naming_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_profile_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_symmetric_endpoint_contract COMMAND zima_cpp_profile_command_tests --symmetric-endpoints)
    set_tests_properties(zima_cpp_symmetric_endpoint_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_assembly_sketch_properties_tests tests/assembly_sketch_properties_tests.cpp)
    target_link_libraries(zima_cpp_assembly_sketch_properties_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_assembly_sketch_properties_tests COMMAND zima_cpp_assembly_sketch_properties_tests)
    set_tests_properties(zima_cpp_assembly_sketch_properties_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sketch_properties_command_tests tests/sketch_properties_command_tests.cpp)
    target_link_libraries(zima_cpp_sketch_properties_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sketch_properties_command_tests COMMAND zima_cpp_sketch_properties_command_tests)
    set_tests_properties(zima_cpp_sketch_properties_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sweep_point_reference_tests tests/sweep_point_reference_tests.cpp)
    target_link_libraries(zima_cpp_sweep_point_reference_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sweep_point_reference_tests COMMAND zima_cpp_sweep_point_reference_tests)
    set_tests_properties(zima_cpp_sweep_point_reference_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_construction_curve_reference_tests tests/construction_curve_reference_tests.cpp)
    target_link_libraries(zima_cpp_construction_curve_reference_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_construction_curve_reference_tests COMMAND zima_cpp_construction_curve_reference_tests)
    set_tests_properties(zima_cpp_construction_curve_reference_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_model_dimension_layout_command_tests tests/model_dimension_layout_command_tests.cpp)
    target_link_libraries(zima_cpp_model_dimension_layout_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_model_dimension_layout_command_tests COMMAND zima_cpp_model_dimension_layout_command_tests)
    set_tests_properties(zima_cpp_model_dimension_layout_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_drill_reference_command_tests tests/drill_reference_command_tests.cpp)
    target_link_libraries(zima_cpp_drill_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_drill_reference_command_tests COMMAND zima_cpp_drill_reference_command_tests)
    set_tests_properties(zima_cpp_drill_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_profile_reference_command_tests tests/profile_reference_command_tests.cpp)
    target_link_libraries(zima_cpp_profile_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_profile_reference_command_tests COMMAND zima_cpp_profile_reference_command_tests)
    set_tests_properties(zima_cpp_profile_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_primitive_reference_command_tests tests/primitive_reference_command_tests.cpp)
    target_link_libraries(zima_cpp_primitive_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_primitive_reference_command_tests COMMAND zima_cpp_primitive_reference_command_tests)
    set_tests_properties(zima_cpp_primitive_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_construction_reference_occurrence_tests tests/construction_reference_occurrence_tests.cpp)
    add_executable(zima_cpp_external_placement_source_tests tests/external_placement_source_tests.cpp)
    target_link_libraries(zima_cpp_external_placement_source_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_external_placement_source_tests COMMAND zima_cpp_external_placement_source_tests)
    add_executable(zima_cpp_external_placement_workspace_tests tests/external_placement_workspace_tests.cpp)
    target_link_libraries(zima_cpp_external_placement_workspace_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_external_placement_workspace_tests COMMAND zima_cpp_external_placement_workspace_tests)
    set_tests_properties(zima_cpp_external_placement_workspace_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_construction_reference_occurrence_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_construction_reference_occurrence_tests COMMAND zima_cpp_construction_reference_occurrence_tests)
    set_tests_properties(zima_cpp_construction_reference_occurrence_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_construction_reference_command_tests tests/construction_reference_command_tests.cpp)
    target_link_libraries(zima_cpp_construction_reference_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_construction_reference_command_tests COMMAND zima_cpp_construction_reference_command_tests)
    set_tests_properties(zima_cpp_construction_reference_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_template_object_command_tests tests/template_object_command_tests.cpp)
    target_link_libraries(zima_cpp_template_object_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_template_object_command_tests COMMAND zima_cpp_template_object_command_tests)
    set_tests_properties(zima_cpp_template_object_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_template_command_tests tests/template_command_tests.cpp)
    target_link_libraries(zima_cpp_template_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_template_command_tests COMMAND zima_cpp_template_command_tests)
    set_tests_properties(zima_cpp_template_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_command_host_tests tests/command_host_tests.cpp)
    target_link_libraries(zima_cpp_command_host_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_command_host_tests COMMAND zima_cpp_command_host_tests)
    set_tests_properties(zima_cpp_command_host_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_command_dispatcher_tests tests/command_dispatcher_tests.cpp)
    target_link_libraries(zima_cpp_command_dispatcher_tests PRIVATE zima_commands)
    add_test(NAME zima_cpp_command_dispatcher_tests COMMAND zima_cpp_command_dispatcher_tests)
    add_test(NAME zima_cpp_external_placement_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_linked_sketch_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_linked_owned_sketch_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_linked_owned_sketch_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_LINKED_SKETCH_ONLY=1;ZIMA_VERIFY_LINKED_OWNED_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 150 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_rotation_axis_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_rotation_axis_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ROTATION_AXIS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_linked_sketch_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_LINKED_SKETCH_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 150 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_external_placement_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_PLACEMENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 150)
    add_test(NAME zima_cpp_component_properties_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_component_properties_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COMPONENT_REFERENCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/component-reference-flow")
    add_test(NAME zima_cpp_component_reference_flow_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/component-reference-flow")
    set_tests_properties(zima_cpp_component_reference_flow_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_COMPONENT_REFERENCE_FLOW=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/component-placement-controls")
    add_test(NAME zima_cpp_component_placement_controls_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/component-placement-controls")
    set_tests_properties(zima_cpp_component_placement_controls_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_COMPONENT_REFERENCE_FLOW=1;ZIMA_VERIFY_COMPONENT_PLACEMENT_CONTROLS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/editor-windows")
    add_test(NAME zima_cpp_editor_windows_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/editor-windows")
    set_tests_properties(zima_cpp_editor_windows_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE=1;ZIMA_VERIFY_EDITOR_WINDOWS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_variant_insert_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_variant_insert_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_FILE_MANAGER_ONLY=1;ZIMA_VERIFY_VARIANT_INSERT=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/component-edge-mate")
    add_test(NAME zima_cpp_component_edge_mate_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/component-edge-mate")
    set_tests_properties(zima_cpp_component_edge_mate_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_COMPONENT_REFERENCE_FLOW=1;ZIMA_VERIFY_EDGE_MATES=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    foreach(drag_fixture_kind independent repeated)
        set(drag_fixture_dir "${CMAKE_SOURCE_DIR}/../build/verification/purple-mixed-${drag_fixture_kind}")
        add_test(NAME zima_cpp_component_drag_${drag_fixture_kind}_ui_contract COMMAND zima-cad-cpp --verify-startup
            "--working-directory=${drag_fixture_dir}")
        set_tests_properties(zima_cpp_component_drag_${drag_fixture_kind}_ui_contract PROPERTIES
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE=${drag_fixture_dir}/mixed.asmz;ZIMA_VERIFY_DRAG_FIXTURE_KIND=${drag_fixture_kind};ZIMA_VERIFY_ASSEMBLY_DRAG_HISTORY=1;ZIMA_VERIFY_DRAG_SCENE_ORACLE=1;ZIMA_VERIFY_DRAG_REFERENCE_ORACLE=1"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    endforeach()
    set(drag_fixture_dir "${CMAKE_SOURCE_DIR}/../build/verification/purple-mixed-source-change")
    add_test(NAME zima_cpp_component_drag_source_change_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${drag_fixture_dir}")
    set_tests_properties(zima_cpp_component_drag_source_change_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_NAVIGATION_FILE=${drag_fixture_dir}/mixed.asmz;ZIMA_VERIFY_DRAG_FIXTURE_KIND=repeated;ZIMA_VERIFY_ASSEMBLY_DRAG_HISTORY=1;ZIMA_VERIFY_HISTORY_SOURCE_CHANGE_FILE=${drag_fixture_dir}/fixed.prtz;ZIMA_VERIFY_DRAG_REFERENCE_ORACLE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/copy-save-test")
    add_test(NAME zima_cpp_pattern_exclusions_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/copy-save-test")
    set_tests_properties(zima_cpp_pattern_exclusions_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COPY_SAVE_ONLY=1;ZIMA_VERIFY_PATTERN_EXCLUSIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240)
    add_test(NAME zima_cpp_planar_pattern_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/copy-save-test")
    set_tests_properties(zima_cpp_planar_pattern_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COPY_SAVE_ONLY=1;ZIMA_VERIFY_PATTERN_EXCLUSIONS_ONLY=1;ZIMA_VERIFY_PLANAR_PATTERN_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240)
    add_test(NAME zima_cpp_derived_copy_save_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/copy-save-test")
    set_tests_properties(zima_cpp_derived_copy_save_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COPY_SAVE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/derived-copy-test")
    add_test(NAME zima_cpp_derived_copy_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/derived-copy-test")
    add_test(NAME zima_cpp_pattern_dimensions_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_pattern_dimensions_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DERIVED_COPY_ONLY=1;ZIMA_VERIFY_PATTERN_DIMENSIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_derived_copy_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DERIVED_COPY_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300)
    add_test(NAME zima_cpp_sketch_context_conversion_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_context_conversion_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_PROTOTYPE_ONLY=1;ZIMA_VERIFY_SKETCH_CONTEXT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_transition_plane_picker_ui_contract COMMAND zima_cpp_ui_contract_tests)
    set_tests_properties(zima_cpp_transition_plane_picker_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_END_PLANES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 60)
    add_test(NAME zima_cpp_feature_prototype_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_feature_axes_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_feature_axes_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_AXES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_surface_placement_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_pending_curve_point_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_pending_curve_point_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_PENDING_CURVE_POINT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_surface_placement_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SURFACE_PLACEMENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_feature_prototype_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_PROTOTYPE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_feature_modeling_wire_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_feature_ordered_up_to_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_feature_cylindrical_up_to_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_feature_cylindrical_up_to_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CYLINDRICAL_UP_TO_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_feature_ordered_up_to_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ORDERED_UP_TO_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_feature_selection_ui_contract COMMAND zima-cad-cpp --verify-startup)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sketch-profile-wire-fixtures")
    add_test(NAME zima_cpp_sketch_profile_wire_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sketch-profile-wire-fixtures")
    set_tests_properties(zima_cpp_sketch_profile_wire_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_SELECTION_ONLY=1;ZIMA_VERIFY_SELECTION_SKETCH_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}" TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_feature_side_reversal_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_feature_side_reversal_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_SIDE_REVERSAL_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/reference-repair-fixtures")
    add_test(NAME zima_cpp_reference_repair_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/reference-repair-fixtures")
    set_tests_properties(zima_cpp_reference_repair_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_REFERENCE_REPAIR_ONLY=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_assembly_history_cursor_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assembly_history_cursor_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ASSEMBLY_HISTORY_CURSOR_ONLY=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_feature_selection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_SELECTION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    foreach(form_name IN ITEMS BridgeLance CornerGusset90 DimpledHole VentilationWindow)
        add_test(NAME "zima_cpp_factory_${form_name}_preview_ui_contract" COMMAND zima-cad-cpp --verify-startup)
        set_tests_properties("zima_cpp_factory_${form_name}_preview_ui_contract" PROPERTIES
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_SELECTION_ONLY=1;ZIMA_VERIFY_SELECTION_FILE=${CMAKE_SOURCE_DIR}/../config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/${form_name}.prtz"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    endforeach()
    add_test(NAME zima_cpp_factory_nose_washer_preview_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_factory_nose_washer_preview_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_SELECTION_ONLY=1;ZIMA_VERIFY_SELECTION_FILE=${CMAKE_SOURCE_DIR}/../config/lib/02-ENGINEERING-TABLES/05-FASTENERS/06-WASHERS/05-LOCK/02-FORMED-NOSE/NTW-CSN021753-M04.0.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_feature_modeling_wire_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_MODELING_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_placement_origin_preview_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_placement_origin_preview_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_PLACEMENT_ORIGIN_PREVIEW_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_feature_type_transition_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_feature_type_transition_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_TYPE_TRANSITION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_import_drawn_feature_wire_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_import_drawn_feature_wire_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY=1;ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY=1;ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW=1;ZIMA_VERIFY_IMPORT_BODY_FRAME=1;ZIMA_VERIFY_IMPORT_DRAWN_FEATURE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_import_drawn_cut_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_import_drawn_cut_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_IMPORTED_BODY_ONLY=1;ZIMA_VERIFY_IMPORT_EXTRUSION_ONLY=1;ZIMA_VERIFY_IMPORT_PLANE_VISIBILITY=1;ZIMA_VERIFY_IMPORT_FEATURE_PREVIEW=1;ZIMA_VERIFY_IMPORT_BODY_FRAME=1;ZIMA_VERIFY_IMPORT_DRAWN_FEATURE=1;ZIMA_VERIFY_IMPORT_DRAWN_CUT=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_roles_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_roles_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SKETCH_ROLES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_axis_up_to_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_browser_workspace_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_documentation_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_documentation_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DOCUMENTATION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_file_manager_workspace_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_component_browser_workspace_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_component_browser_workspace_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FILE_MANAGER_ONLY=1;ZIMA_VERIFY_COMPONENT_BROWSER_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_step_tabs_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_step_tabs_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_STEP_TABS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_cpp_browser_workspace_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BROWSER_WORKSPACE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_cpp_file_manager_workspace_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FILE_MANAGER_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_cpp_axis_up_to_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_AXIS_UP_TO_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_feature_axis_ends_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_feature_axis_ends_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_AXIS_ENDS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_assembly_curves_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assembly_curves_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE FIXTURES_REQUIRED assembly_curve_fixture
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ASSEMBLY_CURVE_MODEL=${CMAKE_CURRENT_BINARY_DIR}/assembly-curve-features/reference-curves.asmz")
    add_test(NAME zima_cpp_sheet_calibration_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sheet_calibration_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SHEET_CALIBRATION_ONLY=1")
    add_test(NAME zima_cpp_placement_origin_drag_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_placement_origin_drag_ui_contract PROPERTIES
        TIMEOUT 180 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_PLACEMENT_ORIGIN_DRAG_ONLY=1")
    add_test(NAME zima_cpp_vector_profiles_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_vector_profiles_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_VECTOR_PROFILES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_sphere_mate_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sphere_mate_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SPHERE_MATE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_create_component_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_tangent_mate_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_tangent_mate_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_TANGENT_MATE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    set_tests_properties(zima_cpp_create_component_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_CREATE_COMPONENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_cylinder_mate_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_cylinder_mate_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_CYLINDER_MATE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_named_views_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_named_views_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_NAMED_VIEWS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    add_test(NAME zima_cpp_assistant_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assistant_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ASSISTANT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    add_test(NAME zima_cpp_console_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_updates_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_fonts_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_fonts_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_UPDATES_ONLY=1;ZIMA_VERIFY_FONTS_ONLY=1")
    add_test(NAME zima_cpp_application_lifecycle_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_application_lifecycle_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_APPLICATION_LIFECYCLE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_updates_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_UPDATES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_work_plane_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_rotation_handle_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_rotation_handle_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_ROTATION_HANDLE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_work_plane_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_WORK_PLANE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    add_test(NAME zima_cpp_holes_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_edge_treatment_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_edge_treatment_creation_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_symmetric_edge_treatment_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_symmetric_edge_treatment_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1;ZIMA_VERIFY_SYMMETRIC_ENDPOINTS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_treatment_selection_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_treatment_selection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1;ZIMA_VERIFY_TREATMENT_SELECTION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_form_topology_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_form_topology_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1;ZIMA_VERIFY_FORM_TOPOLOGY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    set_tests_properties(zima_cpp_edge_treatment_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600)
    set_tests_properties(zima_cpp_edge_treatment_creation_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_CREATION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 300)
    add_test(NAME zima_cpp_drill_opening_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_drill_opening_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_EDGE_TREATMENT_ONLY=1;ZIMA_VERIFY_DRILL_OPENING=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_holes_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_HOLES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_console_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    add_test(NAME zima_cpp_workspace_startup_contract
        COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_workspace_startup_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_sketch_grips_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_perpendicular_junction_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_perpendicular_junction_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BODY_SKETCH_ONLY=1;ZIMA_VERIFY_PERPENDICULAR_JUNCTION_UI_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/coordinate-incidence-ui")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/rounded-tangent-wing-ui")
    add_test(NAME zima_cpp_rounded_tangent_wing_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/rounded-tangent-wing-ui")
    set_tests_properties(zima_cpp_rounded_tangent_wing_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ROUNDED_TANGENT_WING_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 600)
    add_test(NAME zima_cpp_sketch_coordinate_incidence_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/coordinate-incidence-ui")
    set_tests_properties(zima_cpp_sketch_coordinate_incidence_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COORDINATE_INCIDENCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_nested_body_sketch_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_nested_body_sketch_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_NESTED_BODY_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_sketch_grips_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BODY_SKETCH_ONLY=1;ZIMA_VERIFY_SKETCH_GRIPS_ONLY=1"
        TIMEOUT 90)
    add_test(NAME zima_cpp_assembly_refresh_ui_contract COMMAND zima-cad-cpp --verify-startup)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/refresh-scope-test")
    add_test(NAME zima_cpp_refresh_scope_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/refresh-scope-test")
    set_tests_properties(zima_cpp_refresh_scope_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_REFRESH_SCOPE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    # The source picker enumerates the working directory. Keep this fixture
    # independent of the number of unrelated files in Projects/test.
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/family-table-ui-contract")
    add_test(NAME zima_cpp_family_table_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/family-table-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/family-labels-ui-contract")
    add_test(NAME zima_cpp_family_labels_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/family-labels-ui-contract")
    add_test(NAME zima_cpp_native_title_block_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_native_title_block_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_NATIVE_TITLE_BLOCK_ONLY=1"
        TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_family_labels_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FAMILY_ONLY=1;ZIMA_VERIFY_FAMILY_LABELS_ONLY=1"
        TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_body_scale_ui_contract COMMAND zima-cad-cpp --verify-startup)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/cam-body-ui-contract")
    add_test(NAME zima_cpp_cam_body_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/cam-body-ui-contract")
    set_tests_properties(zima_cpp_cam_body_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CAM_BODY_ONLY=1"
        TIMEOUT 180 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/cam-body-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/press-brake-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/print-ui-contract")
    add_test(NAME zima_cpp_print_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/print-ui-contract")
    set_tests_properties(zima_cpp_print_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CAM_BODY_ONLY=1;ZIMA_VERIFY_PRINT_ONLY=1"
        TIMEOUT 150 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/print-ui-contract")
    add_test(NAME zima_cpp_press_brake_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/press-brake-ui-contract")
    set_tests_properties(zima_cpp_press_brake_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CAM_BODY_ONLY=1;ZIMA_VERIFY_PRESS_BRAKE_ONLY=1"
        TIMEOUT 150 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/press-brake-ui-contract")
    add_test(NAME zima_airfoil_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_airfoil_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_AIRFOIL=1"
        TIMEOUT 420 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    if(ZIMA_ENABLE_FEM_MESHER)
        add_test(NAME zima_external_air_ui_contract COMMAND zima-cad-cpp --verify-startup)
        set_tests_properties(zima_external_air_ui_contract PROPERTIES
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_AIRFOIL=1;ZIMA_VERIFY_EXTERNAL_AIR=1"
            TIMEOUT 420 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    endif()
    add_test(NAME zima_venturi_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_venturi_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_VENTURI=1"
        TIMEOUT 90 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_wire_fem_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_wire_fem_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FEM_BODY_ONLY=1;ZIMA_VERIFY_WIRE_FEM=1"
        TIMEOUT 150 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_fem_body_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_assembly_fem_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assembly_fem_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FEM_BODY_ONLY=1;ZIMA_VERIFY_ASSEMBLY_FEM=1"
        TIMEOUT 240 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_fem_shaft_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_fem_shaft_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FEM_BODY_ONLY=1;ZIMA_VERIFY_FEM_SHAFT=1"
        TIMEOUT 180 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_render_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_infill_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_infill_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_RENDER_ONLY=1;ZIMA_VERIFY_INFILL=1"
        TIMEOUT 180 RUN_SERIAL TRUE WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_render_compact_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_render_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_RENDER_ONLY=1"
        TIMEOUT 180 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_render_compact_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_RENDER_ONLY=1;ZIMA_VERIFY_RENDER_COMPACT=1"
        TIMEOUT 180 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_fem_body_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FEM_BODY_ONLY=1"
        TIMEOUT 180 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_body_link_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_body_link_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BODY_LINK_ONLY=1"
        TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_body_scale_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BODY_SCALE_ONLY=1"
        TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_family_table_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FAMILY_ONLY=1"
        TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_selection_filter_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_selection_filter_ui_contract PROPERTIES
        ENVIRONMENT "ZIMA_VERIFY_SELECTION_FILTER_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/family-rename-ui-contract")
    add_test(NAME zima_cpp_family_rename_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/family-rename-ui-contract")
    set_tests_properties(zima_cpp_family_rename_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FAMILY_RENAME_ONLY=1"
        TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_assembly_refresh_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_REFRESH_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_assembly_visibility_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assembly_visibility_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_VISIBILITY_ONLY=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1"
        TIMEOUT 120 LABELS "gui;assembly" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_section_ui_contract COMMAND zima-cad-cpp --verify-startup)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/drawing-file-rename-ui-contract")
    add_test(NAME zima_cpp_drawing_file_rename_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/drawing-file-rename-ui-contract")
    set_tests_properties(zima_cpp_drawing_file_rename_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_FEATURE_PROTOTYPE_ONLY=1;ZIMA_VERIFY_DRAWING_RENAME_ONLY=1"
        RUN_SERIAL TRUE TIMEOUT 120 WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_section_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SECTIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_compact_window_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_compact_window_ui_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_COMPACT_WINDOW_ONLY=1" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_symbol_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_symbol_controls_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_symbol_controls_ui_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_SYMBOL_CONTROLS_ONLY=1" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    set_tests_properties(zima_cpp_symbol_ui_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SYMBOLS_ONLY=1" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_template_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_external_circular_profiles_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_external_face_reference_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_external_trim_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_external_circle_trim_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_external_circle_trim_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_TRIM_ONLY=1;ZIMA_VERIFY_EXTERNAL_TRIM_CIRCLE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_external_trim_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_TRIM_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_external_face_reference_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_FACE_REFERENCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_external_curve_centers_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_external_curve_centers_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_CURVE_CENTERS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 900)
    set_tests_properties(zima_cpp_external_circular_profiles_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EXTERNAL_CIRCULAR_PROFILES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_start_templates_mm_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_surface_texture_scene_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_surface_texture_scene_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TEXTURE_SCENE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_pattern_texture_scene_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_pattern_texture_scene_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TEXTURE_SCENE_ONLY=1;ZIMA_VERIFY_PATTERN_TEXTURES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_start_templates_mm_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_NEW_DOCUMENT_OPTIONS_ONLY=1;ZIMA_VERIFY_NEW_DOCUMENT_LENGTH=mm"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 150 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_new_document_options_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_relation_templates_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_history_deletion_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_missing_profile_scene_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_missing_profile_scene_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_MISSING_PROFILE_SCENE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_history_deletion_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_HISTORY_DELETION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_relation_templates_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_RELATION_TEMPLATES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 60)
    set_tests_properties(zima_cpp_new_document_options_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_NEW_DOCUMENT_OPTIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    set_tests_properties(zima_cpp_template_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_TEMPLATES_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_show_erase_ui_contract COMMAND zima-cad-drawing-harness --verify-show-erase)
    set_tests_properties(zima_cpp_show_erase_ui_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_measurement_dimension_ui_contract COMMAND zima-cad-drawing-harness --verify-measurements)
    add_test(NAME zima_cpp_drawing_rotational_dimension_ui_contract COMMAND zima-cad-drawing-harness --verify-measurements)
    set_tests_properties(zima_cpp_drawing_rotational_dimension_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ROTATIONAL_DIMENSIONS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_drawing_parallel_ui_contract COMMAND zima-cad-drawing-harness --verify-measurements)
    set_tests_properties(zima_cpp_drawing_parallel_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DRAWING_PARALLEL_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_drawing_clearance_ui_contract COMMAND zima-cad-drawing-harness --verify-measurements)
    set_tests_properties(zima_cpp_drawing_clearance_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DRAWING_CLEARANCE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    add_test(NAME zima_cpp_drawing_surface_contour_ui_contract COMMAND zima-cad-drawing-harness --verify-measurements)
    set_tests_properties(zima_cpp_drawing_surface_contour_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SURFACE_CONTOURS_DRAWING=${CMAKE_SOURCE_DIR}/../config/lib/02-ENGINEERING-TABLES/05-FASTENERS/04-SCREWS/01-HEX-HEAD/03-FULL-AB/0000-index/HHS-ISO4017-REFERENCE.drwz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_drawing_balloon_ui_contract COMMAND zima-cad-drawing-harness --verify-balloons)
    set_tests_properties(zima_cpp_drawing_balloon_ui_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_cpp_measurement_dimension_ui_contract PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_drawing_ui_contract COMMAND zima-cad-drawing-harness --verify-ui)
    add_test(NAME zima_cpp_drawing_format_ui_contract COMMAND zima-cad-drawing-harness --verify-ui)
    set_tests_properties(zima_cpp_drawing_format_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DRAWING_FORMAT=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_drawing_box_selection_ui_contract COMMAND zima-cad-drawing-harness --verify-ui)
    set_tests_properties(zima_cpp_drawing_box_selection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DRAWING_BOX_SELECTION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_solid_state_drawing_gui_fixture COMMAND zima_cpp_solid_state_drawing_tests)
    set_tests_properties(zima_cpp_solid_state_drawing_gui_fixture PROPERTIES
        ENVIRONMENT "ZIMA_SOLID_STATE_DRAWING_FIXTURE=${CMAKE_BINARY_DIR}/solid-state-drawing-gui"
        FIXTURES_SETUP solid_state_drawing_gui TIMEOUT 60)
    add_test(NAME zima_cpp_solid_state_drawing_ui_contract COMMAND zima-cad-drawing-harness --verify-ui)
    set_tests_properties(zima_cpp_solid_state_drawing_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SOLID_STATE_DRAWING=${CMAKE_BINARY_DIR}/solid-state-drawing-gui/views.drwz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." FIXTURES_REQUIRED solid_state_drawing_gui RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_drawing_view_controls_ui_contract COMMAND zima-cad-drawing-harness --verify-view-controls)
    add_test(NAME zima_cpp_drawing_repeat_ui_contract COMMAND zima-cad-drawing-harness --verify-measurements)
    add_test(NAME zima_cpp_empty_roughness_ui_contract COMMAND zima-cad-drawing-harness --verify-ui)
    set_tests_properties(zima_cpp_empty_roughness_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EMPTY_ROUGHNESS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    set_tests_properties(zima_cpp_drawing_repeat_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_DRAWING_REPEAT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_solid_state_drawing_chain_gui_fixture COMMAND zima_cpp_solid_state_drawing_tests --curved-chain)
    set_tests_properties(zima_cpp_solid_state_drawing_chain_gui_fixture PROPERTIES
        ENVIRONMENT "ZIMA_SOLID_STATE_DRAWING_FIXTURE=${CMAKE_BINARY_DIR}/solid-state-drawing-chain-gui"
        FIXTURES_SETUP solid_state_drawing_chain_gui TIMEOUT 60)
    add_test(NAME zima_cpp_solid_state_drawing_chain_ui_contract COMMAND zima-cad-drawing-harness --verify-ui)
    set_tests_properties(zima_cpp_solid_state_drawing_chain_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SOLID_STATE_DRAWING_CHAIN=1;ZIMA_VERIFY_SOLID_STATE_DRAWING=${CMAKE_BINARY_DIR}/solid-state-drawing-chain-gui/views.drwz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." FIXTURES_REQUIRED solid_state_drawing_chain_gui RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_drawing_breaks_ui_contract COMMAND zima-cad-drawing-harness --verify-breaks)
    add_test(NAME zima_cpp_drawing_details_ui_contract COMMAND zima-cad-drawing-harness --verify-details)
    set_tests_properties(zima_cpp_drawing_details_ui_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}")
    set_tests_properties(zima_cpp_drawing_view_controls_ui_contract zima_cpp_drawing_breaks_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    add_test(NAME zima_cpp_drawing_source_picker_contract COMMAND zima-cad-drawing-harness --verify-source-picker)
    set_tests_properties(zima_cpp_drawing_source_picker_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 90)
    set_tests_properties(zima_cpp_drawing_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_dimension_layout_contract_tests tests/dimension_layout_contract_tests.cpp)
    target_link_libraries(zima_cpp_dimension_layout_contract_tests PRIVATE zima_drawing_render zima_drawing zima_assembly zima_viewer zima_ui nlohmann_json::nlohmann_json)
    add_test(NAME zima_cpp_dimension_layout_contract_tests COMMAND zima_cpp_dimension_layout_contract_tests)
    set_tests_properties(zima_cpp_dimension_layout_contract_tests PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_show_erase_contract_tests tests/show_erase_contract_tests.cpp)
    target_link_libraries(zima_cpp_show_erase_contract_tests PRIVATE zima_workspace zima_drawing)
    add_test(NAME zima_cpp_show_erase_contract_tests COMMAND zima_cpp_show_erase_contract_tests)
    add_executable(zima_cpp_measurement_dimension_contract_tests tests/measurement_dimension_contract_tests.cpp)
    add_executable(zima_cpp_measurement_picker_tests tests/measurement_picker_tests.cpp)
    target_link_libraries(zima_cpp_measurement_picker_tests PRIVATE zima_workspace zima_drawing)
    add_test(NAME zima_cpp_measurement_picker_tests COMMAND zima_cpp_measurement_picker_tests)
    target_link_libraries(zima_cpp_measurement_dimension_contract_tests PRIVATE zima_workspace zima_drawing zima_kernel_occt zima_document_core nlohmann_json::nlohmann_json)
    add_test(NAME zima_cpp_measurement_dimension_contract_tests COMMAND zima_cpp_measurement_dimension_contract_tests)
    add_executable(zima_cpp_drawing_contract_tests tests/drawing_contract_tests.cpp)
    add_executable(zima_cpp_drawing_handedness_tests tests/drawing_handedness_tests.cpp)
    target_link_libraries(zima_cpp_drawing_handedness_tests PRIVATE zima_drawing_render zima_viewer)
    add_test(NAME zima_cpp_drawing_handedness_tests COMMAND zima_cpp_drawing_handedness_tests)
    set_tests_properties(zima_cpp_drawing_handedness_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}" RUN_SERIAL TRUE)
    add_executable(zima_cpp_drawing_text_coverage_tests tests/drawing_text_coverage_tests.cpp)
    target_link_libraries(zima_cpp_drawing_text_coverage_tests PRIVATE zima_drawing_render)
    add_test(NAME zima_cpp_drawing_text_coverage_tests COMMAND zima_cpp_drawing_text_coverage_tests)
    set_tests_properties(zima_cpp_drawing_text_coverage_tests PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_thread_drawing_tests tests/thread_drawing_tests.cpp)
    target_link_libraries(zima_cpp_thread_drawing_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_thread_drawing_tests COMMAND zima_cpp_thread_drawing_tests)
    set_tests_properties(zima_cpp_thread_drawing_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    target_link_libraries(zima_cpp_drawing_contract_tests PRIVATE zima_workspace zima_drawing)
    add_test(NAME zima_cpp_drawing_contract_tests COMMAND zima_cpp_drawing_contract_tests)
    add_test(NAME zima_cpp_drawing_sources_tests COMMAND zima_cpp_drawing_contract_tests --verify-sources)
    set_tests_properties(zima_cpp_drawing_sources_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_drawing_contract_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_drawing_contract_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_cross_language_persistence_emitter
        tests/cross_language_persistence_emitter.cpp)
    target_link_libraries(zima_cpp_cross_language_persistence_emitter PRIVATE
        zima_document_core zima_assembly zima_drawing)
    add_test(NAME zima_cpp_owned_profile_reference_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_owned_profile_reference_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_OWNED_PROFILE_REFERENCE_ONLY=1"
        TIMEOUT 120)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/application-tools-ui-contract")
    add_test(NAME zima_cpp_application_tools_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/application-tools-ui-contract")
    add_test(NAME zima_cpp_rectangle_external_contact_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_circle_alignment_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_circle_alignment_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CIRCLE_ALIGNMENT_ONLY=1"
        TIMEOUT 240 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_rectangle_external_contact_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_RECTANGLE_EXTERNAL_CONTACT_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_application_tools_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/application-tools-ui-contract"
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_APPLICATION_TOOLS_ONLY=1"
        TIMEOUT 120)
    add_test(NAME zima_cpp_surface_profile_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_surface_profile_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SURFACE_ONLY=1"
        TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_dimension_entry_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_dimension_entry_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_DIMENSION_ENTRY_ONLY=1"
        TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_coincident_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_angle_sector_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_angle_sector_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ANGLE_SECTOR_ONLY=1"
        RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_assembly_presentation_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_assembly_presentation_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_PRESENTATION_ONLY=1"
        RUN_SERIAL TRUE TIMEOUT 120)
    set_tests_properties(zima_cpp_sketch_coincident_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_COINCIDENT_ONLY=1"
        TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_offset_ui_contract COMMAND zima-cad-cpp --verify-startup)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sketch-interaction-fixtures")
    add_test(NAME zima_cpp_sketch_mirror_ui_contract COMMAND zima-cad-cpp --working-directory=${CMAKE_BINARY_DIR}/sketch-interaction-fixtures --verify-startup)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sketch-rectangle-fixtures")
    add_test(NAME zima_cpp_sketch_symmetric_rectangle_ui_contract COMMAND zima-cad-cpp --working-directory=${CMAKE_BINARY_DIR}/sketch-rectangle-fixtures --verify-startup)
    set_tests_properties(zima_cpp_sketch_symmetric_rectangle_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_MIRROR_ONLY=1;ZIMA_VERIFY_SYMMETRIC_RECTANGLE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_sketch_common_tangent_ui_contract COMMAND zima-cad-cpp --working-directory=${CMAKE_BINARY_DIR}/sketch-interaction-fixtures --verify-startup)
    add_test(NAME zima_cpp_form_edge_edit_hover_ui_contract COMMAND zima-cad-cpp --working-directory=${CMAKE_BINARY_DIR}/sketch-interaction-fixtures --verify-startup)
    set_tests_properties(zima_cpp_form_edge_edit_hover_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FORM_EDGE_DISPLAY_ONLY=1;ZIMA_FORM_EDGE_EDIT_FIXTURE=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/form-edge-equal-length.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    set_tests_properties(zima_cpp_sketch_common_tangent_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_COMMON_TANGENT_ONLY=1;ZIMA_FORM_EDGE_SKETCH_FIXTURE=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/form-edge-dimensioned-arcs.json;ZIMA_FORM_EDGE_LIMIT_FIXTURE=${CMAKE_SOURCE_DIR}/tests/fixtures/sketch/form-edge-limits.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    set_tests_properties(zima_cpp_sketch_mirror_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_MIRROR_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_sketch_view_memory_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_view_memory_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_SKETCH_VIEW_MEMORY_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_sketch_external_midpoint_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_external_midpoint_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_EXTERNAL_MIDPOINT_UI_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_sketch_parallel_inference_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_parallel_inference_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_SKETCH_PARALLEL_INFERENCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_test(NAME zima_cpp_placed_sketch_reference_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_cylindrical_angle_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_three_point_arc_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_three_point_arc_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_THREE_POINT_ARC_ONLY=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_cylindrical_angle_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CYLINDRICAL_ANGLE_ONLY=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_placed_sketch_reference_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PLACED_SKETCH_REFERENCE_ONLY=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_form_sweep_sketch_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sheet_form_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sheet_form_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SHEET_FORM_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_form_sweep_sketch_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_FORM_SWEEP_SKETCH_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_endpoint_priority_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_corner_chain_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_equal_endpoint_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_entry_view_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_mechanism_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_mechanism_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_SKETCH_MECHANISM_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_arc_size_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_curve_fillet_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_offset_tangent_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_noncircular_offset_tangent_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_noncircular_offset_tangent_ui_contract PROPERTIES
        LABELS "mandatory;sketcher;gui" RUN_SERIAL TRUE TIMEOUT 300
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_NONCIRCULAR_OFFSET_TANGENT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_sketch_offset_tangent_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_OFFSET_TANGENT_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE LABELS "mandatory;sketcher")
    add_test(NAME zima_cpp_flat_end_correction_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_flat_end_correction_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_FLAT_END_CORRECTION_ONLY=1"
        TIMEOUT 240 RUN_SERIAL TRUE LABELS "mandatory;sheet;sketcher")
    set_tests_properties(zima_cpp_sketch_curve_fillet_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CURVE_FILLET_ONLY=1"
        TIMEOUT 240 RUN_SERIAL TRUE LABELS "mandatory;sketcher")
    set_tests_properties(zima_cpp_sketch_arc_size_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_SKETCH_ARC_SIZE_ONLY=1"
        TIMEOUT 240 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_sketch_entry_view_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ENTRY_VIEW_ONLY=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_sketch_equal_endpoint_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_EQUAL_ENDPOINT_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_four_equal_corners_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_symmetric_equal_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_symmetric_equal_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SYMMETRIC_EQUAL_ONLY=1"
        TIMEOUT 180 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_sketch_equal_corner_drag_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_equal_corner_drag_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CORNER_CHAIN_ONLY=1;ZIMA_VERIFY_CORNER_EQUAL_FOUR=1;ZIMA_VERIFY_CORNER_EQUAL_DRAG=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_sketch_four_equal_corners_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CORNER_CHAIN_ONLY=1;ZIMA_VERIFY_CORNER_EQUAL_FOUR=1;ZIMA_VERIFY_CORNER_EQUAL_DIMENSION=1"
        TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_sketch_corner_chain_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CORNER_CHAIN_ONLY=1"
        TIMEOUT 120)
    add_test(NAME zima_cpp_sketch_arc_direction_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_sketch_slot_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_opening_axis_direction_ui_contract COMMAND zima-cad-cpp --verify-startup)
    add_test(NAME zima_cpp_opening_copy_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_opening_copy_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_OPENING_COPY=1"
        TIMEOUT 90 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_opening_axis_direction_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_OPENING_AXIS_DIRECTION=1"
        TIMEOUT 150 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_capsule_dimension_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_capsule_dimension_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PROPERTY_SKETCH_ONLY=1;ZIMA_VERIFY_CAPSULE_DIMENSION_ONLY=1"
        TIMEOUT 90)
    add_test(NAME zima_cpp_system_setup_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_system_setup_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SYSTEM_SETUP_ONLY=1"
        TIMEOUT 90)
    set_tests_properties(zima_cpp_sketch_slot_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_SLOT_ONLY=1"
        TIMEOUT 240)
    add_test(NAME zima_cpp_sketch_symmetry_hover_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_symmetry_hover_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_SYMMETRY_HOVER_ONLY=1"
        TIMEOUT 90)
    add_test(NAME zima_cpp_sketch_feature_axis_reference_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sketch_feature_axis_reference_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_FEATURE_AXIS_REFERENCE_ONLY=1"
        TIMEOUT 90)
    add_test(NAME zima_cpp_spline_tangent_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_spline_tangent_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SPLINE_TANGENT_ONLY=1"
        TIMEOUT 120)
    set_tests_properties(zima_cpp_sketch_arc_direction_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ARC_DIRECTION_ONLY=1"
        TIMEOUT 120)
    set_tests_properties(zima_cpp_sketch_endpoint_priority_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SKETCH_ENDPOINT_PRIORITY_ONLY=1"
        TIMEOUT 120)
    set_tests_properties(zima_cpp_sketch_offset_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_OFFSET_ONLY=1"
        TIMEOUT 120)
    add_executable(zima_cpp_sketch_offset_geometry_tests tests/sketch_offset_geometry_tests.cpp)
    add_executable(zima_cpp_sketch_offset_tangent_tests tests/sketch_offset_tangent_tests.cpp)
    target_link_libraries(zima_cpp_sketch_offset_tangent_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_offset_tangent_contract COMMAND zima_cpp_sketch_offset_tangent_tests)
    set_tests_properties(zima_cpp_sketch_offset_tangent_contract PROPERTIES LABELS "mandatory;sketcher")
    add_executable(zima_cpp_sketch_noncircular_offset_tangent_tests tests/sketch_noncircular_offset_tangent_tests.cpp)
    target_link_libraries(zima_cpp_sketch_noncircular_offset_tangent_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_noncircular_offset_tangent_contract COMMAND zima_cpp_sketch_noncircular_offset_tangent_tests)
    set_tests_properties(zima_cpp_sketch_noncircular_offset_tangent_contract PROPERTIES LABELS "mandatory;sketcher")
    add_executable(zima_cpp_work_plane_contract_tests tests/work_plane_contract_tests.cpp)
    target_link_libraries(zima_cpp_work_plane_contract_tests PRIVATE zima_command_host)
    target_compile_options(zima_cpp_work_plane_contract_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_work_plane_contract_tests COMMAND zima_cpp_work_plane_contract_tests)
    set_tests_properties(zima_cpp_work_plane_contract_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")

    add_executable(zima_cpp_holes_command_tests tests/holes_command_tests.cpp)
    add_executable(zima_cpp_sheet_cut_wire_preview_tests tests/sheet_cut_wire_preview_tests.cpp)
    # This preview deliberately links no solid kernel: properties and pointer
    # interaction must work exclusively from persisted display geometry.
    target_link_libraries(zima_cpp_sheet_cut_wire_preview_tests PRIVATE zima_document_core Qt6::Gui)
    target_compile_options(zima_cpp_sheet_cut_wire_preview_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_sheet_cut_wire_preview_tests COMMAND zima_cpp_sheet_cut_wire_preview_tests)
    set_tests_properties(zima_cpp_sheet_cut_wire_preview_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_bend_command_tests tests/bend_command_tests.cpp)
    add_executable(zima_cpp_bend_side_attachment_tests tests/bend_side_attachment_tests.cpp)
    target_link_libraries(zima_cpp_bend_side_attachment_tests PRIVATE zima_command_host)
    target_compile_options(zima_cpp_bend_side_attachment_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_bend_side_attachment_tests COMMAND zima_cpp_bend_side_attachment_tests)
    set_tests_properties(zima_cpp_bend_side_attachment_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;sheet-branches" TIMEOUT 600)
    add_test(NAME zima_cpp_sheet_revolution_anchor_tests COMMAND zima_cpp_bend_side_attachment_tests --revolution-anchors)
    set_tests_properties(zima_cpp_sheet_revolution_anchor_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;sheet-branches" TIMEOUT 120)
    add_executable(zima_cpp_bending_tools_tests tests/bending_tools_tests.cpp)
    target_link_libraries(zima_cpp_bending_tools_tests PRIVATE zima_workspace TKTopAlgo Qt6::Core)
    target_compile_options(zima_cpp_bending_tools_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_bending_tools_tests COMMAND zima_cpp_bending_tools_tests)
    set_tests_properties(zima_cpp_bending_tools_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;sheet-tools")
    add_executable(zima_cpp_press_brake_box_tests tests/press_brake_box_tests.cpp)
    target_link_libraries(zima_cpp_press_brake_box_tests PRIVATE zima_command_host zima_cam_native TKPrim TKBRep TKTopAlgo)
    target_link_options(zima_cpp_press_brake_box_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    target_compile_options(zima_cpp_press_brake_box_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_press_brake_box_tests COMMAND zima_cpp_press_brake_box_tests)
    add_executable(zima_cpp_press_brake_tests tests/press_brake_tests.cpp)
    target_link_libraries(zima_cpp_press_brake_tests PRIVATE zima_workspace zima_cam_native TKPrim TKBRep TKTopAlgo)
    target_link_options(zima_cpp_press_brake_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    target_compile_options(zima_cpp_press_brake_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_press_brake_tests COMMAND zima_cpp_press_brake_tests)
    add_executable(zima_cpp_sheet_profile_tests tests/sheet_profile_tests.cpp)
    add_executable(zima_cpp_mech_keyway_tests tests/mech_keyway_tests.cpp)
    add_executable(zima_cpp_mech_groove_tests tests/mech_groove_tests.cpp)
    add_executable(zima_cpp_mech_v_pulley_tests tests/mech_v_pulley_tests.cpp)
    add_executable(zima_cpp_part_block_tests tests/part_block_tests.cpp)
    target_link_libraries(zima_cpp_part_block_tests PRIVATE zima_workspace zima_kernel_occt)
    add_test(NAME zima_cpp_part_block_tests COMMAND zima_cpp_part_block_tests)
    add_executable(zima_gear_alignment_tests tests/gear_alignment_tests.cpp)
    target_link_libraries(zima_gear_alignment_tests PRIVATE zima_workspace zima_kernel_occt zima_assembly_mechanisms)
    add_test(NAME zima_gear_alignment_tests COMMAND zima_gear_alignment_tests)
    add_executable(zima_cpp_native_pitch_circle_tests tests/native_pitch_circle_tests.cpp)
    target_link_libraries(zima_cpp_native_pitch_circle_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_native_pitch_circle_tests COMMAND zima_cpp_native_pitch_circle_tests)
    set_tests_properties(zima_cpp_native_pitch_circle_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 60)
    target_link_libraries(zima_cpp_mech_v_pulley_tests PRIVATE zima_workspace TKTopAlgo Qt6::Core)
    add_test(NAME zima_cpp_mech_v_pulley_tests COMMAND zima_cpp_mech_v_pulley_tests)
    set_tests_properties(zima_cpp_mech_v_pulley_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;mechanics;compatibility")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/mech-v-pulley-ui-contract")
    add_test(NAME zima_cpp_mech_v_pulley_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/mech-v-pulley-ui-contract")
    set_tests_properties(zima_cpp_mech_v_pulley_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MECH_V_PULLEY_WORKSPACE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300 LABELS "mandatory;mechanics;gui")
    target_link_libraries(zima_cpp_mech_groove_tests PRIVATE zima_workspace TKTopAlgo Qt6::Core)
    add_test(NAME zima_cpp_mech_groove_tests COMMAND zima_cpp_mech_groove_tests)
    set_tests_properties(zima_cpp_mech_groove_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;mechanics")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/mech-groove-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/mech-spline-ui-contract")
    add_test(NAME zima_cpp_mech_spline_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/mech-spline-ui-contract")
    set_tests_properties(zima_cpp_mech_spline_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MECH_SPLINE_WORKSPACE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240 LABELS "mandatory;mechanics;gui")
    foreach(profile IN ITEMS fine involute)
        set(profile_dir "${CMAKE_BINARY_DIR}/mech-${profile}-spline-ui-contract")
        file(MAKE_DIRECTORY "${profile_dir}")
        add_test(NAME zima_cpp_mech_${profile}_spline_ui_contract COMMAND zima-cad-cpp --verify-startup
            "--working-directory=${profile_dir}")
        set_tests_properties(zima_cpp_mech_${profile}_spline_ui_contract PROPERTIES
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MECH_SPLINE_WORKSPACE=1;ZIMA_VERIFY_SPLINE_PROFILE=${profile}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240 LABELS "mechanics;gui")
    endforeach()
    add_test(NAME zima_cpp_mech_groove_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/mech-groove-ui-contract")
    set_tests_properties(zima_cpp_mech_groove_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MECH_GROOVE_WORKSPACE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240 LABELS "mandatory;mechanics;gui")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/mech-gear-ui-contract")
    add_test(NAME zima_cpp_sprocket_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sprocket-ui-contract")
    set_tests_properties(zima_cpp_sprocket_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1;ZIMA_VERIFY_SPROCKET_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_frame_layout_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/frame-layout-ui-contract")
    set_tests_properties(zima_cpp_frame_layout_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_FRAME_LAYOUT=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_frame_division_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/frame-division-ui-contract")
    set_tests_properties(zima_cpp_frame_division_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_FRAME_LAYOUT=1;ZIMA_VERIFY_FRAME_DIVISION=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_route_layout_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/route-layout-ui-contract")
    set_tests_properties(zima_cpp_route_layout_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_FRAME_LAYOUT=1;ZIMA_VERIFY_ROUTE_LAYOUT=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_frame_files_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/frame-files-ui-contract")
    set_tests_properties(zima_cpp_frame_files_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_FRAME_LAYOUT=1;ZIMA_VERIFY_FRAME_FILES=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_frame_copies_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/frame-copies-ui-contract")
    set_tests_properties(zima_cpp_frame_copies_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_FRAME_LAYOUT=1;ZIMA_VERIFY_FRAME_COPIES=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_component_positions_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/component-positions-ui-contract")
    set_tests_properties(zima_cpp_component_positions_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_POSITIONS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120)
    add_test(NAME zima_cpp_pitch_coupling_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/pitch-coupling-ui-contract")
    set_tests_properties(zima_cpp_pitch_coupling_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_PITCH_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_spherical_four_bar_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/spherical-four-bar-ui-contract")
    set_tests_properties(zima_cpp_spherical_four_bar_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_SPHERICAL_EXAMPLE=${CMAKE_SOURCE_DIR}/../examples/mechanisms/spherical-four-bar/Spherical-4R.asmz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    add_test(NAME zima_cpp_eccentric_cam_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/eccentric-cam-ui-contract")
    set_tests_properties(zima_cpp_eccentric_cam_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_CAM_EXAMPLE=${CMAKE_SOURCE_DIR}/../examples/mechanisms/eccentric-cam/Eccentric.asmz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    foreach(follower IN ITEMS Roller Flat)
        string(TOLOWER "${follower}" kind)
        add_test(NAME zima_cpp_${kind}_cam_ui_contract COMMAND zima-cad-cpp --verify-startup
            "--working-directory=${CMAKE_BINARY_DIR}/${kind}-cam-ui-contract")
        set_tests_properties(zima_cpp_${kind}_cam_ui_contract PROPERTIES
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_CAM_EXAMPLE=${CMAKE_SOURCE_DIR}/../examples/mechanisms/shaped-cam/${kind}/${follower}.asmz"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    endforeach()
    add_test(NAME zima_cpp_four_bar_closure_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/four-bar-closure-ui-contract")
    set_tests_properties(zima_cpp_four_bar_closure_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_CLOSURE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150)
    add_test(NAME zima_cpp_mech_gear_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/mech-gear-ui-contract")
    set_tests_properties(zima_cpp_mech_gear_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240 LABELS "mandatory;mechanics;gui")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/internal-gear-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bevel-gear-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/worm-ui-contract")
    add_test(NAME zima_cpp_worm_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/worm-ui-contract")
    set_tests_properties(zima_cpp_worm_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1;ZIMA_VERIFY_WORM_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300 LABELS "mechanics;gui")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/worm-wheel-ui-contract")
    add_test(NAME zima_cpp_worm_wheel_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/worm-wheel-ui-contract")
    set_tests_properties(zima_cpp_worm_wheel_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1;ZIMA_VERIFY_WORM_WHEEL_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 900 LABELS "mechanics;gui")
    add_test(NAME zima_cpp_bevel_gear_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/bevel-gear-ui-contract")
    set_tests_properties(zima_cpp_bevel_gear_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1;ZIMA_VERIFY_BEVEL_GEAR_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300 LABELS "mechanics;gui")
    add_test(NAME zima_cpp_internal_gear_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/internal-gear-ui-contract")
    set_tests_properties(zima_cpp_internal_gear_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1;ZIMA_VERIFY_INTERNAL_GEAR_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 300 LABELS "mechanics;gui")
    foreach(mechanics_gui_case IN ITEMS
        "herringbone|ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1,ZIMA_VERIFY_HERRINGBONE_ONLY=1"
        "herringbone_groove|ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1,ZIMA_VERIFY_HERRINGBONE_ONLY=1,ZIMA_VERIFY_HERRINGBONE_GROOVE_ONLY=1"
        "internal_helical|ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1,ZIMA_VERIFY_INTERNAL_HELICAL_ONLY=1"
        "rack|ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1,ZIMA_VERIFY_RACK_ONLY=1"
        "spiral_bevel|ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1,ZIMA_VERIFY_FACE_MILLED_ONLY=bevel"
        "hypoid|ZIMA_VERIFY_MECH_GEAR_WORKSPACE=1,ZIMA_VERIFY_FACE_MILLED_ONLY=hypoid"
        "modeled_thread|ZIMA_VERIFY_CONSOLE_ONLY=1,ZIMA_VERIFY_MODELED_THREAD_ONLY=1"
        "component_parameters|ZIMA_VERIFY_CONSOLE_ONLY=1,ZIMA_VERIFY_COMPONENT_PARAMETERS_ONLY=1")
        string(REPLACE "|" ";" mechanics_gui_case_parts "${mechanics_gui_case}")
        list(GET mechanics_gui_case_parts 0 mechanics_gui_name)
        list(GET mechanics_gui_case_parts 1 mechanics_gui_flags)
        string(REPLACE "," ";" mechanics_gui_flags "${mechanics_gui_flags}")
        file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/${mechanics_gui_name}-ui-contract")
        add_test(NAME zima_cpp_${mechanics_gui_name}_ui_contract COMMAND zima-cad-cpp --verify-startup
            "--working-directory=${CMAKE_BINARY_DIR}/${mechanics_gui_name}-ui-contract")
        set_tests_properties(zima_cpp_${mechanics_gui_name}_ui_contract PROPERTIES
            ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;${mechanics_gui_flags}"
            WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 900 LABELS "mechanics;gui")
    endforeach()
    target_link_libraries(zima_cpp_mech_keyway_tests PRIVATE zima_workspace TKTopAlgo)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/gear-alignment-ui-contract")
    add_test(NAME zima_gear_alignment_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/gear-alignment-ui-contract")
    set_tests_properties(zima_gear_alignment_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1;ZIMA_VERIFY_GEAR_ALIGNMENT=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 150 LABELS "assembly;gui")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/assembly-modes-ui-contract")
    add_test(NAME zima_cpp_assembly_modes_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/assembly-modes-ui-contract")
    set_tests_properties(zima_cpp_assembly_modes_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ASSEMBLY_MODES=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 240 LABELS "mandatory;assembly;gui")
    add_test(NAME zima_cpp_mech_keyway_tests COMMAND zima_cpp_mech_keyway_tests)
    target_link_libraries(zima_cpp_sheet_profile_tests PRIVATE zima_workspace)
    target_link_options(zima_cpp_sheet_profile_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    target_compile_options(zima_cpp_sheet_profile_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_sheet_profile_tests COMMAND zima_cpp_sheet_profile_tests)
    set_tests_properties(zima_cpp_sheet_profile_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-profile-ui-contract")
    add_test(NAME zima_cpp_sheet_profile_ui_contract COMMAND zima-cad-cpp
        --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sheet-profile-ui-contract")
    set_tests_properties(zima_cpp_sheet_profile_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_PROFILE_ONLY=1;ZIMA_VERIFY_HIDDEN_WINDOWS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    add_executable(zima_cpp_modeling_confirmation_tests tests/modeling_confirmation_tests.cpp)
    target_link_libraries(zima_cpp_modeling_confirmation_tests PRIVATE zima_workspace)
    target_compile_options(zima_cpp_modeling_confirmation_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_modeling_confirmation_tests COMMAND zima_cpp_modeling_confirmation_tests)
    set_tests_properties(zima_cpp_modeling_confirmation_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;modeling")
    add_executable(zima_cpp_sheet_exchange_tests tests/sheet_exchange_tests.cpp)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/boundary-surface-ui-contract")
    add_test(NAME zima_cpp_boundary_surface_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/boundary-surface-ui-contract")
    set_tests_properties(zima_cpp_boundary_surface_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_BOUNDARY_SURFACE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/planar-surface-ui-contract")
    add_test(NAME zima_cpp_planar_surface_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/planar-surface-ui-contract")
    set_tests_properties(zima_cpp_planar_surface_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PLANAR_SURFACE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(zima_cpp_boundary_surface_dialog_tests tests/boundary_surface_dialog_tests.cpp)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/loft-ui-contract")
    add_test(NAME zima_cpp_loft_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/loft-ui-contract")
    set_tests_properties(zima_cpp_loft_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_LOFT_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/general-surface-ui-contract")
    add_test(NAME zima_cpp_general_surface_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/general-surface-ui-contract")
    set_tests_properties(zima_cpp_general_surface_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_GENERAL_SURFACE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600 RUN_SERIAL TRUE)
    target_link_libraries(zima_cpp_boundary_surface_dialog_tests PRIVATE zima_ui zima_document_core Qt6::Widgets)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/surface-trim-ui-contract")
    add_test(NAME zima_cpp_surface_trim_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/surface-trim-ui-contract")
    set_tests_properties(zima_cpp_surface_trim_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SURFACE_TRIM_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/surface-intersection-ui-contract")
    add_test(NAME zima_cpp_surface_intersection_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/surface-intersection-ui-contract")
    set_tests_properties(zima_cpp_surface_intersection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SURFACE_INTERSECTION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    target_compile_options(zima_cpp_boundary_surface_dialog_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_boundary_surface_dialog_tests COMMAND zima_cpp_boundary_surface_dialog_tests)
    set_tests_properties(zima_cpp_boundary_surface_dialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    add_executable(zima_cpp_surface_thicken_tests tests/surface_thicken_tests.cpp)
    add_executable(zima_cpp_sheet_form_definition_tests tests/sheet_form_definition_tests.cpp)
    target_link_libraries(zima_cpp_sheet_form_definition_tests PRIVATE zima_document_core zima_kernel_occt TKOffset TKTopAlgo)
    add_test(NAME zima_cpp_sheet_form_definition_tests COMMAND zima_cpp_sheet_form_definition_tests)
    set_tests_properties(zima_cpp_sheet_form_definition_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sheet_form_geometry_tests tests/sheet_form_geometry_tests.cpp)
    add_executable(zima_cpp_sheet_form_command_tests tests/sheet_form_command_tests.cpp)
    target_link_libraries(zima_cpp_sheet_form_command_tests PRIVATE zima_command_host)
    # The combined fixture retains ~291 KiB before entering nested document
    # commands. Match the application's stack reserve for those shared paths.
    target_link_options(zima_cpp_sheet_form_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_sheet_form_command_tests COMMAND zima_cpp_sheet_form_command_tests)
    set_tests_properties(zima_cpp_sheet_form_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_sheet_form_geometry_tests PRIVATE zima_workspace TKOffset TKTopAlgo)
    if(MSVC)
        # Nested native FORM readback shares the application's stack budget.
        target_link_options(zima_cpp_sheet_form_geometry_tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME zima_cpp_sheet_form_geometry_tests COMMAND zima_cpp_sheet_form_geometry_tests)
    add_test(NAME zima_cpp_factory_preview_context_tests COMMAND zima_cpp_sheet_form_geometry_tests --verify-factory-preview-context)
    set_tests_properties(zima_cpp_factory_preview_context_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_test(NAME zima_cpp_sheet_form_copy_tests COMMAND zima_cpp_sheet_form_geometry_tests --copy-matrix)
    add_test(NAME zima_cpp_sheet_form_copy_after_unbend_tests COMMAND zima_cpp_sheet_form_geometry_tests --copy-after-unbend)
    add_test(NAME zima_cpp_sheet_form_copy_exclusions_tests COMMAND zima_cpp_sheet_form_geometry_tests --copy-exclusions)
    set_tests_properties(zima_cpp_sheet_form_copy_tests zima_cpp_sheet_form_copy_after_unbend_tests zima_cpp_sheet_form_copy_exclusions_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_sheet_form_geometry_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "ZIMA_CPP_FORM_PROFILE=1")
    add_test(NAME zima_cpp_factory_dimpled_hole_tests COMMAND zima_cpp_sheet_form_geometry_tests
        --verify-dimpled-hole "config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/DimpledHole.prtz")
    add_test(NAME zima_cpp_factory_bridge_lance_tests COMMAND zima_cpp_sheet_form_geometry_tests
        --verify-bridge-lance "config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/BridgeLance.prtz")
    set_tests_properties(zima_cpp_factory_dimpled_hole_tests zima_cpp_factory_bridge_lance_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    set(corner_form_library "cpp/tests/fixtures/form/CornerGusset90-inward-control.prtz")
    add_test(NAME zima_cpp_factory_finished_corner_tests COMMAND zima_cpp_sheet_form_geometry_tests
        --probe-native-outward-form "config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/CornerGusset90.prtz" 1 1)
    foreach(angle IN ITEMS 60 120)
        add_test(NAME zima_cpp_corner_form_angle_${angle}_tests COMMAND zima_cpp_sheet_form_geometry_tests
            --verify-angle-form "config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/CornerGusset90.prtz" "${angle}")
        set_tests_properties(zima_cpp_corner_form_angle_${angle}_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    endforeach()
    add_test(NAME zima_cpp_factory_outward_window_tests COMMAND zima_cpp_sheet_form_geometry_tests
        --probe-native-outward-form "config/lib/01-ZIMA-CAD/01-SHEETMETAL/01-FORM/VentilationWindow.prtz" 1 2)
    set_tests_properties(zima_cpp_factory_finished_corner_tests zima_cpp_factory_outward_window_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 180)
    set_tests_properties(zima_cpp_factory_outward_window_tests PROPERTIES ENVIRONMENT "ZIMA_CPP_FORM_PERSIST=1")
    add_test(NAME zima_cpp_corner_form_roundtrip_copy_tests COMMAND zima_cpp_sheet_form_geometry_tests --verify-solid-corner "${corner_form_library}" 1 1)
    set_tests_properties(zima_cpp_corner_form_roundtrip_copy_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 600 FIXTURES_SETUP corner_form_native)
    add_test(NAME zima_cpp_corner_form_workspace_copy_tests COMMAND zima_cpp_sheet_form_geometry_tests
        --verify-workspace-corner-copy-matrix "build/form-diagnostic/CornerGusset90Placed.prtz")
    set_tests_properties(zima_cpp_corner_form_workspace_copy_tests PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 600 FIXTURES_REQUIRED corner_form_native)
    foreach(copy_case IN ITEMS add cut overlap-add overlap-cut touch-add touch-cut large-add large-cut)
        add_test(NAME "zima_cpp_ordinary_copy_batch_${copy_case}" COMMAND zima_cpp_sheet_form_geometry_tests --compare-ordinary-copy-batch "${copy_case}")
        set_tests_properties("zima_cpp_ordinary_copy_batch_${copy_case}" PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 60)
    endforeach()
    add_test(NAME zima_cpp_corner_form_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_corner_form_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 360
        FIXTURES_REQUIRED corner_form_native
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_CORNER_FORM_ONLY=1")
    foreach(corner_pair IN ITEMS "0.5,2" "1,2" "2,4" "3,6")
        string(REPLACE "," ";" corner_dimensions "${corner_pair}")
        list(GET corner_dimensions 0 corner_thickness)
        list(GET corner_dimensions 1 corner_radius)
        add_test(NAME "zima_cpp_corner_form_range_${corner_thickness}_${corner_radius}" COMMAND zima_cpp_sheet_form_geometry_tests --verify-solid-corner "${corner_form_library}" "${corner_thickness}" "${corner_radius}")
        set_tests_properties("zima_cpp_corner_form_range_${corner_thickness}_${corner_radius}" PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "ZIMA_CPP_FORM_RANGE_ONLY=1" RUN_SERIAL TRUE TIMEOUT 60)
    endforeach()
    foreach(corner_thickness IN ITEMS 0.5 1 2 3 4)
        add_test(NAME "zima_cpp_corner_form_tight_${corner_thickness}" COMMAND zima_cpp_sheet_form_geometry_tests --verify-solid-corner "${corner_form_library}" "${corner_thickness}" "${corner_thickness}")
        set_tests_properties("zima_cpp_corner_form_tight_${corner_thickness}" PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." ENVIRONMENT "ZIMA_CPP_FORM_RANGE_ONLY=1" RUN_SERIAL TRUE TIMEOUT 60)
    endforeach()
    target_link_libraries(zima_cpp_surface_thicken_tests PRIVATE zima_workspace zima_document_core zima_kernel_occt TKTopAlgo)
    target_link_options(zima_cpp_surface_thicken_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_surface_thicken_tests COMMAND zima_cpp_surface_thicken_tests)
    add_executable(zima_cpp_loft_document_tests tests/loft_document_tests.cpp)
    target_link_libraries(zima_cpp_loft_document_tests PRIVATE zima_workspace zima_document_core zima_kernel_occt TKTopAlgo)
    if(MSVC)
        target_link_options(zima_cpp_loft_document_tests PRIVATE /STACK:8388608)
        target_compile_options(zima_cpp_loft_document_tests PRIVATE /utf-8)
    endif()
    add_test(NAME zima_cpp_loft_document_tests COMMAND zima_cpp_loft_document_tests)
    add_test(NAME zima_cpp_mixed_loft_offset_document_contract COMMAND zima_cpp_loft_document_tests
        --verify-mixed-offsets "${CMAKE_CURRENT_BINARY_DIR}/mixed-loft-offset-documents")
    set_tests_properties(zima_cpp_mixed_loft_offset_document_contract PROPERTIES
        TIMEOUT 900 RUN_SERIAL TRUE FIXTURES_SETUP mixed_loft_offset_documents)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/mixed-loft-offset-ui")
    add_test(NAME zima_cpp_mixed_loft_offset_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/mixed-loft-offset-ui")
    set_tests_properties(zima_cpp_mixed_loft_offset_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_LOFT_ONLY=1;ZIMA_VERIFY_MIXED_LOFT_FILE=${CMAKE_BINARY_DIR}/mixed-loft-offset-documents/mixed-solid.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 300 RUN_SERIAL TRUE
        FIXTURES_REQUIRED mixed_loft_offset_documents)
    add_executable(zima_cpp_loft_tests tests/loft_tests.cpp)
    target_link_libraries(zima_cpp_loft_tests PRIVATE zima_kernel_occt TKTopAlgo)
    if(MSVC)
        target_link_options(zima_cpp_loft_tests PRIVATE /STACK:8388608)
        target_compile_options(zima_cpp_loft_tests PRIVATE /utf-8)
    endif()
    add_test(NAME zima_cpp_loft_tests COMMAND zima_cpp_loft_tests)
    add_executable(zima_cpp_loft_offset_tests tests/loft_offset_tests.cpp)
    add_executable(zima_cpp_directional_projection_tests
        tests/directional_projection_tests.cpp
        modules/kernel_occt/src/directional_projection.cpp)
    target_link_libraries(zima_cpp_directional_projection_tests PRIVATE
        TKernel TKMath TKG2d TKG3d TKGeomBase TKBRep TKGeomAlgo TKTopAlgo TKPrim TKBO TKBool TKShHealing)
    target_compile_features(zima_cpp_directional_projection_tests PRIVATE cxx_std_20)
    target_compile_options(zima_cpp_directional_projection_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_directional_projection_tests COMMAND zima_cpp_directional_projection_tests)
    add_executable(zima_cpp_projection_history_tests tests/projection_history_tests.cpp)
    target_link_libraries(zima_cpp_projection_history_tests PRIVATE zima_kernel_occt TKTopAlgo TKBO)
    target_compile_options(zima_cpp_projection_history_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_projection_history_tests COMMAND zima_cpp_projection_history_tests)
    add_executable(zima_cpp_wrapping_history_tests tests/wrapping_history_tests.cpp)
    target_link_libraries(zima_cpp_wrapping_history_tests PRIVATE zima_kernel_occt TKPrim TKDESTEP TKTopAlgo)
    target_link_options(zima_cpp_wrapping_history_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    target_compile_options(zima_cpp_wrapping_history_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_wrapping_history_tests COMMAND zima_cpp_wrapping_history_tests)
    add_executable(zima_cpp_wrapping_document_tests tests/wrapping_document_tests.cpp)
    target_link_libraries(zima_cpp_wrapping_document_tests PRIVATE zima_workspace zima_kernel_occt TKTopAlgo)
    if(MSVC)
        target_compile_options(zima_cpp_wrapping_document_tests PRIVATE /utf-8)
        target_link_options(zima_cpp_wrapping_document_tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME zima_cpp_wrapping_document_tests COMMAND zima_cpp_wrapping_document_tests)
    add_executable(zima_cpp_projection_document_tests tests/projection_document_tests.cpp)
    target_link_libraries(zima_cpp_projection_document_tests PRIVATE zima_workspace zima_kernel_occt TKPrim TKDESTEP TKTopAlgo)
    if(MSVC)
        target_compile_options(zima_cpp_projection_document_tests PRIVATE /utf-8)
        target_link_options(zima_cpp_projection_document_tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME zima_cpp_projection_document_tests COMMAND zima_cpp_projection_document_tests)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/projection-ui-contract")
    add_test(NAME zima_cpp_projection_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/projection-ui-contract")
    set_tests_properties(zima_cpp_projection_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_PROJECTION_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 300 RUN_SERIAL TRUE)
    target_link_libraries(zima_cpp_loft_offset_tests PRIVATE zima_kernel_occt TKTopAlgo)
    if(MSVC)
        target_link_options(zima_cpp_loft_offset_tests PRIVATE /STACK:8388608)
        target_compile_options(zima_cpp_loft_offset_tests PRIVATE /utf-8)
    endif()
    add_test(NAME zima_cpp_mixed_loft_thin_contract COMMAND zima_cpp_loft_offset_tests --thin)
    add_test(NAME zima_cpp_mixed_loft_shell_contract COMMAND zima_cpp_loft_offset_tests --shell)
    set_tests_properties(zima_cpp_mixed_loft_thin_contract zima_cpp_mixed_loft_shell_contract
        PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    add_executable(zima_cpp_boundary_surface_tests tests/boundary_surface_tests.cpp)
    if(MSVC)
        # Combined surface fixtures use ~832 KiB before nested OCCT calls.
        # Match the product and the other combined Windows regression suites.
        target_link_options(zima_cpp_boundary_surface_tests PRIVATE /STACK:8388608)
    endif()
    target_link_libraries(zima_cpp_boundary_surface_tests PRIVATE zima_workspace zima_document_core zima_kernel_occt zima_viewer TKTopAlgo TKGeomAlgo)
    add_test(NAME zima_cpp_boundary_surface_tests COMMAND zima_cpp_boundary_surface_tests)
    add_test(NAME zima_cpp_surface_network_tests COMMAND zima_cpp_boundary_surface_tests --network)
    set_tests_properties(zima_cpp_surface_network_tests PROPERTIES TIMEOUT 600 RUN_SERIAL TRUE)
    # Isolated surface research: no GUI, OCCT, persistence or placement changes.
    add_executable(zima_cpp_transition_surface_tests tests/transition_surface_tests.cpp research/transition_surface.cpp)
    target_include_directories(zima_cpp_transition_surface_tests PRIVATE research)
    target_link_libraries(zima_cpp_transition_surface_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_transition_surface_tests COMMAND zima_cpp_transition_surface_tests)
    add_executable(zima_cpp_transition_model_tests tests/transition_model_tests.cpp research/transition_model.cpp research/transition_surface.cpp)
    target_include_directories(zima_cpp_transition_model_tests PRIVATE research)
    target_link_libraries(zima_cpp_transition_model_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_transition_model_tests COMMAND zima_cpp_transition_model_tests)
    add_executable(zima_cpp_transition_half_tests tests/transition_half_tests.cpp research/transition_pattern.cpp research/transition_half.cpp research/transition_model.cpp research/transition_surface.cpp)
    target_include_directories(zima_cpp_transition_half_tests PRIVATE research)
    target_link_libraries(zima_cpp_transition_half_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_transition_half_tests COMMAND zima_cpp_transition_half_tests)
    add_executable(zima_cpp_transition_sheet_tests tests/transition_sheet_tests.cpp research/transition_sketches.cpp research/transition_sheet.cpp research/transition_half.cpp research/transition_model.cpp research/transition_surface.cpp)
    target_include_directories(zima_cpp_transition_sheet_tests PRIVATE research)
    target_link_libraries(zima_cpp_transition_sheet_tests PRIVATE zima_sketcher zima_kernel_occt TKBRep TKTopAlgo)
    add_test(NAME zima_cpp_transition_sheet_tests COMMAND zima_cpp_transition_sheet_tests)
    add_executable(zima_cpp_sheet_transition_command_tests tests/sheet_transition_command_tests.cpp)
    add_executable(zima_cpp_transition_attachment_tests tests/transition_attachment_tests.cpp)
    target_link_libraries(zima_cpp_transition_attachment_tests PRIVATE zima_workspace TKBRep TKTopAlgo)
    add_test(NAME zima_cpp_transition_attachment_tests COMMAND zima_cpp_transition_attachment_tests)
    set_tests_properties(zima_cpp_transition_attachment_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 900 ENVIRONMENT "ZIMA_CPP_EAGER_ANALYSIS=1")
    target_link_libraries(zima_cpp_sheet_transition_command_tests PRIVATE zima_workspace TKBRep TKTopAlgo)
    target_link_options(zima_cpp_sheet_transition_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_cpp_sheet_transition_command_tests COMMAND zima_cpp_sheet_transition_command_tests)
    set_tests_properties(zima_cpp_sheet_transition_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 LABELS "sheet-branch;mandatory")
    set_tests_properties(zima_cpp_sheet_transition_command_tests PROPERTIES FIXTURES_SETUP sheet_transition_fixture ENVIRONMENT "ZIMA_CPP_EAGER_ANALYSIS=1")
    add_test(NAME zima_cpp_sheet_transition_thickness_contract COMMAND zima_cpp_sheet_transition_command_tests)
    set_tests_properties(zima_cpp_sheet_transition_thickness_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240
        ENVIRONMENT "ZIMA_VERIFY_TRANSITION_THICKNESS=1;ZIMA_CPP_EAGER_ANALYSIS=1")
    add_test(NAME zima_cpp_sheet_transition_marking_contract COMMAND zima_cpp_sheet_transition_command_tests)
    set_tests_properties(zima_cpp_sheet_transition_marking_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180
        ENVIRONMENT "ZIMA_VERIFY_TRANSITION_MARKS=1")
    add_test(NAME zima_cpp_sheet_transition_ui_contract COMMAND zima-cad-cpp --verify-startup)
    set_tests_properties(zima_cpp_sheet_transition_ui_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 120
        FIXTURES_REQUIRED sheet_transition_fixture
        ENVIRONMENT "ZIMA_VERIFY_SHEET_TRANSITION=${CMAKE_SOURCE_DIR}/../build/transition-model/native-transition.prtz")
    add_executable(zima-transition-study research/transition_study.cpp research/transition_pattern.cpp research/transition_half.cpp research/transition_model.cpp research/transition_surface.cpp app/application_settings.cpp)
    target_link_libraries(zima-transition-study PRIVATE zima_sketcher zima_viewer zima_ui Qt6::Widgets)
    target_compile_options(zima-transition-study PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_transition_study_ui_contract COMMAND zima-transition-study --verify)
    set_tests_properties(zima_cpp_transition_study_ui_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." RUN_SERIAL TRUE TIMEOUT 90)
    target_link_libraries(zima_cpp_sheet_exchange_tests PRIVATE zima_workspace zima_kernel_occt TKTopAlgo Qt6::Core)
    if(MSVC)
        target_link_options(zima_cpp_sheet_exchange_tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME zima_cpp_sheet_exchange_tests COMMAND zima_cpp_sheet_exchange_tests)
    set_tests_properties(zima_cpp_sheet_exchange_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "sheet-branch;mandatory")
    add_test(NAME zima_cpp_sheet_boundary_skeleton_contract COMMAND zima_cpp_sheet_exchange_tests --boundary-skeleton)
    set_tests_properties(zima_cpp_sheet_boundary_skeleton_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "sheet-branch;mandatory")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-exchange-ui-contract")
    add_test(NAME zima_cpp_sheet_exchange_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sheet-exchange-ui-contract")
    set_tests_properties(zima_cpp_sheet_exchange_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_EXCHANGE=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-same-body-ui-contract")
    add_test(NAME zima_cpp_sheet_same_body_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sheet-same-body-ui-contract")
    set_tests_properties(zima_cpp_sheet_same_body_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_EXCHANGE=1;ZIMA_VERIFY_SHEET_SAME_BODY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/surface-shell-source-ui-contract")
    add_test(NAME zima_cpp_surface_shell_source_ui_contract COMMAND zima-cad-cpp
        --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/surface-shell-source-ui-contract")
    set_tests_properties(zima_cpp_surface_shell_source_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SURFACE_SHELL_SOURCE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/line-bend-ui-contract")
    add_test(NAME zima_cpp_line_bend_ui_contract COMMAND zima-cad-cpp
        --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/line-bend-ui-contract")
    set_tests_properties(zima_cpp_line_bend_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_LINE_BEND_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_executable(zima_cpp_sheet_calibration_tests tests/sheet_calibration_tests.cpp)
    target_link_libraries(zima_cpp_sheet_calibration_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_sheet_calibration_tests COMMAND zima_cpp_sheet_calibration_tests)
    set_tests_properties(zima_cpp_sheet_calibration_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sheet_state_tests tests/sheet_state_tests.cpp)
    add_executable(zima_cpp_sheet_state_cone_tests tests/sheet_state_cone_tests.cpp)
    target_link_libraries(zima_cpp_sheet_state_cone_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_sheet_state_cone_tests COMMAND zima_cpp_sheet_state_cone_tests)
    set_tests_properties(zima_cpp_sheet_state_cone_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sheet_state_command_tests tests/sheet_state_command_tests.cpp)
    target_link_libraries(zima_cpp_sheet_state_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_sheet_state_command_tests COMMAND zima_cpp_sheet_state_command_tests)
    set_tests_properties(zima_cpp_sheet_state_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_sheet_state_dialog_tests tests/sheet_state_dialog_tests.cpp)
    target_link_libraries(zima_cpp_sheet_state_dialog_tests PRIVATE zima_ui zima_document_core zima_viewer Qt6::Widgets)
    target_compile_options(zima_cpp_sheet_state_dialog_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_sheet_state_dialog_tests COMMAND zima_cpp_sheet_state_dialog_tests)
    set_tests_properties(zima_cpp_sheet_state_dialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
    target_link_libraries(zima_cpp_sheet_state_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_sheet_state_tests COMMAND zima_cpp_sheet_state_tests)
    set_tests_properties(zima_cpp_sheet_state_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-state-ui-contract")
    add_test(NAME zima_cpp_sheet_state_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sheet-state-ui-contract")
    set_tests_properties(zima_cpp_sheet_state_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_STATE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-state-ui-contract" TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/solid-state-ui-contract")
    add_test(NAME zima_cpp_solid_state_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/solid-state-ui-contract")
    set_tests_properties(zima_cpp_solid_state_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SOLID_STATE_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/solid-state-sweep-ui-contract")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/solid-state-failed-ui-contract")
    add_test(NAME zima_cpp_solid_state_failed_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/solid-state-failed-ui-contract")
    set_tests_properties(zima_cpp_solid_state_failed_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_SOLID_STATE_FAILED_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_solid_state_sweep_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/solid-state-sweep-ui-contract")
    set_tests_properties(zima_cpp_solid_state_sweep_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SOLID_STATE_SWEEPS_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240 RUN_SERIAL TRUE)
    add_executable(zima_cpp_flat_command_tests tests/flat_command_tests.cpp)
    add_executable(zima_sheet_tab_tests tests/sheet_tab_tests.cpp)
    target_link_libraries(zima_sheet_tab_tests PRIVATE zima_workspace zima_kernel_occt TKBRep TKTopAlgo)
    target_link_options(zima_sheet_tab_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/STACK:8388608>)
    add_test(NAME zima_sheet_tab_tests COMMAND zima_sheet_tab_tests)
    add_executable(zima_transition_tab_tests tests/transition_tab_tests.cpp)
    target_link_libraries(zima_transition_tab_tests PRIVATE zima_kernel_occt zima_document_core)
    add_test(NAME zima_transition_tab_tests COMMAND zima_transition_tab_tests)
    add_executable(zima_cpp_sheet_branch_tests tests/sheet_branch_tests.cpp)
    add_executable(zima_cpp_sheet_transform_tests tests/sheet_transform_tests.cpp)
    target_link_libraries(zima_cpp_sheet_transform_tests PRIVATE zima_command_host zima_kernel_occt)
    target_compile_options(zima_cpp_sheet_transform_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_sheet_transform_tests COMMAND zima_cpp_sheet_transform_tests)
    set_tests_properties(zima_cpp_sheet_transform_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_sheet_transform_tests PROPERTIES LABELS "sheet-branch;mandatory" FIXTURES_SETUP sheet_transform_fixture TIMEOUT 120)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-transform-ui-contract" "${CMAKE_BINARY_DIR}/sketch-toolbar-ui-contract")
    add_test(NAME zima_cpp_sheet_transform_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sheet-transform-ui-contract")
    set_tests_properties(zima_cpp_sheet_transform_ui_contract PROPERTIES
        LABELS "sheet-branch;mandatory;gui" FIXTURES_REQUIRED sheet_transform_fixture RUN_SERIAL TRUE TIMEOUT 180
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SHEET_TRANSFORM_ONLY=1")
    add_test(NAME zima_cpp_sketch_toolbar_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sketch-toolbar-ui-contract")
    set_tests_properties(zima_cpp_sketch_toolbar_ui_contract PROPERTIES RUN_SERIAL TRUE TIMEOUT 180
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SKETCH_TOOLBAR_ONLY=1")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sketch-check-ui-contract")
    add_test(NAME zima_cpp_sketch_check_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sketch-check-ui-contract")
    set_tests_properties(zima_cpp_sketch_check_ui_contract PROPERTIES RUN_SERIAL TRUE TIMEOUT 180
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SKETCH_CHECK_ONLY=1")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sketch-reference-retirement-ui-contract")
    add_test(NAME zima_cpp_sketch_reference_retirement_ui_contract COMMAND zima-cad-cpp --verify-startup
        "--working-directory=${CMAKE_BINARY_DIR}/sketch-reference-retirement-ui-contract")
    set_tests_properties(zima_cpp_sketch_reference_retirement_ui_contract PROPERTIES RUN_SERIAL TRUE TIMEOUT 180
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.."
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CONSOLE_ONLY=1;ZIMA_VERIFY_SKETCH_REFERENCE_RETIREMENT_ONLY=1")
    target_link_libraries(zima_cpp_sheet_branch_tests PRIVATE zima_command_host zima_kernel_occt TKTopAlgo)
    target_compile_options(zima_cpp_sheet_branch_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    foreach(contact IN ITEMS separated point-contact edge-contact face-contact overlap contained common-parent line-bend)
        add_test(NAME zima_cpp_sheet_branch_${contact} COMMAND zima_cpp_sheet_branch_tests ${contact} "${CMAKE_CURRENT_BINARY_DIR}/sheet-branch-contract")
        set_tests_properties(zima_cpp_sheet_branch_${contact} PROPERTIES
            LABELS "sheet-branch;mandatory" WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180)
    endforeach()
    set_tests_properties(zima_cpp_sheet_branch_common-parent PROPERTIES FIXTURES_SETUP sheet_branch_fixture)
    file(MAKE_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/sheet-branch-ui-contract")
    add_test(NAME zima_cpp_sheet_branch_gui COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_CURRENT_BINARY_DIR}/sheet-branch-ui-contract")
    set_tests_properties(zima_cpp_sheet_branch_gui PROPERTIES
        LABELS "sheet-branch;mandatory" FIXTURES_REQUIRED sheet_branch_fixture
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 600 RUN_SERIAL TRUE
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_HIDDEN_WINDOWS=1;ZIMA_VERIFY_CUT_SHEET_ATTACHMENTS=${CMAKE_CURRENT_BINARY_DIR}/sheet-branch-contract/common-parent/fork-overlap.prtz;ZIMA_VERIFY_SHEET_BRANCH_MODE=1")
    target_link_libraries(zima_cpp_flat_command_tests PRIVATE zima_command_host zima_kernel_occt TKTopAlgo)
    target_compile_options(zima_cpp_flat_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_flat_command_tests COMMAND zima_cpp_flat_command_tests)
    set_tests_properties(zima_cpp_flat_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_bend_command_tests PRIVATE zima_command_host TKBO TKTopAlgo)
    target_compile_options(zima_cpp_bend_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_bend_arc_only_contract COMMAND zima_cpp_bend_command_tests --arc-only)
    add_test(NAME zima_cpp_bend_end_constraints_contract COMMAND zima_cpp_bend_command_tests --verify-bend-end-constraints)
    set_tests_properties(zima_cpp_bend_end_constraints_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;sheet-branch;sketcher")
    set_tests_properties(zima_cpp_bend_arc_only_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bend-downstream-material" "${CMAKE_BINARY_DIR}/bend-downstream-material-ui")
    add_test(NAME zima_cpp_bend_downstream_material_contract COMMAND zima_cpp_bend_command_tests
        --verify-bend-downstream-tube "${CMAKE_BINARY_DIR}/bend-downstream-material/source.prtz")
    set_tests_properties(zima_cpp_bend_downstream_material_contract PROPERTIES
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;sheet-branch"
        FIXTURES_SETUP bend-downstream-material TIMEOUT 240 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_bend_downstream_material_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/bend-downstream-material-ui")
    set_tests_properties(zima_cpp_bend_downstream_material_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ARC_ONLY_BEND=1;ZIMA_VERIFY_BEND_DOWNSTREAM_MATERIAL=${CMAKE_BINARY_DIR}/bend-downstream-material/source.prtz"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." LABELS "mandatory;sheet-branch"
        FIXTURES_REQUIRED bend-downstream-material TIMEOUT 240 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/bend-arc-ui-contract")
    add_test(NAME zima_cpp_bend_arc_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/bend-arc-ui-contract")
    set_tests_properties(zima_cpp_bend_arc_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ARC_ONLY_BEND=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 240 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-revolution-anchors-ui")
    add_test(NAME zima_cpp_sheet_revolution_anchors_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sheet-revolution-anchors-ui")
    set_tests_properties(zima_cpp_sheet_revolution_anchors_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_REVOLUTION_ANCHORS=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 180 RUN_SERIAL TRUE)
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-tab-block-opening-ui")
    add_test(NAME zima_cpp_sheet_tab_block_opening_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sheet-tab-block-opening-ui")
    set_tests_properties(zima_cpp_sheet_tab_block_opening_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_REVOLUTION_ANCHORS=1;ZIMA_VERIFY_SHEET_TAB=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 210 RUN_SERIAL TRUE)
    add_test(NAME zima_cpp_bend_command_tests COMMAND zima_cpp_bend_command_tests)
    add_test(NAME zima_cpp_sheet_cut_skin_to_skin_contract COMMAND zima_cpp_bend_command_tests --verify-sheet-cut-skin-to-skin)
    set_tests_properties(zima_cpp_sheet_cut_skin_to_skin_contract PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/sheet-cut-skin-ui-contract")
    add_test(NAME zima_cpp_sheet_cut_skin_ui_contract COMMAND zima-cad-cpp --verify-startup
        --working-directory "${CMAKE_BINARY_DIR}/sheet-cut-skin-ui-contract")
    set_tests_properties(zima_cpp_sheet_cut_skin_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_SHEET_CUT_SKIN_ONLY=1"
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/.." TIMEOUT 120 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_bend_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    add_executable(zima_cpp_twisted_sheet_tests tests/twisted_sheet_tests.cpp)
    target_link_libraries(zima_cpp_twisted_sheet_tests PRIVATE zima_workspace zima_kernel_occt TKTopAlgo)
    target_compile_options(zima_cpp_twisted_sheet_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_twisted_sheet_tests COMMAND zima_cpp_twisted_sheet_tests)
    add_test(NAME zima_cpp_twisted_sheet_axis_transport_tests COMMAND zima_cpp_twisted_sheet_tests --axis-transport)
    add_test(NAME zima_cpp_twisted_sheet_dimension_tests COMMAND zima_cpp_twisted_sheet_tests --dimensions)
    set_tests_properties(zima_cpp_twisted_sheet_axis_transport_tests zima_cpp_twisted_sheet_dimension_tests
        zima_cpp_solid_state_twist_attachment_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    set_tests_properties(zima_cpp_twisted_sheet_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_holes_command_tests PRIVATE zima_command_host)
    target_compile_options(zima_cpp_holes_command_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME zima_cpp_holes_command_tests COMMAND zima_cpp_holes_command_tests)
    set_tests_properties(zima_cpp_holes_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_sketch_offset_geometry_tests PRIVATE zima_sketcher)
    add_test(NAME zima_cpp_sketch_offset_geometry_tests COMMAND zima_cpp_sketch_offset_geometry_tests)
    add_executable(zima_cpp_exact_spline_contract_tests tests/exact_spline_contract_tests.cpp)
    add_executable(zima_cpp_external_circular_profiles_tests tests/external_circular_profiles_tests.cpp)
    add_executable(zima_cpp_external_trim_boundary_tests tests/external_trim_boundary_tests.cpp)
    add_executable(zima_cpp_face_plane_intersection_tests tests/face_plane_intersection_tests.cpp)
    add_executable(zima_cpp_curve_plane_intersection_tests tests/curve_plane_intersection_tests.cpp)
    target_link_libraries(zima_cpp_curve_plane_intersection_tests PRIVATE zima_kernel_occt)
    add_test(NAME zima_cpp_curve_plane_intersection_tests COMMAND zima_cpp_curve_plane_intersection_tests)
    target_link_libraries(zima_cpp_face_plane_intersection_tests PRIVATE zima_workspace zima_kernel_occt)
    add_test(NAME zima_cpp_face_plane_intersection_tests COMMAND zima_cpp_face_plane_intersection_tests)
    add_executable(zima_cpp_ordered_up_to_kernel_tests tests/ordered_up_to_kernel_tests.cpp)
    target_link_libraries(zima_cpp_ordered_up_to_kernel_tests PRIVATE zima_kernel_occt TKBO TKPrim TKBRep)
    add_test(NAME zima_cpp_ordered_up_to_kernel_tests COMMAND zima_cpp_ordered_up_to_kernel_tests)
    target_link_libraries(zima_cpp_external_trim_boundary_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_external_trim_boundary_tests COMMAND zima_cpp_external_trim_boundary_tests)
    target_link_libraries(zima_cpp_external_circular_profiles_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_external_circular_profiles_tests COMMAND zima_cpp_external_circular_profiles_tests)
    add_executable(zima_cpp_external_curve_centers_tests tests/external_curve_centers_tests.cpp)
    target_link_libraries(zima_cpp_external_curve_centers_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_external_curve_centers_tests COMMAND zima_cpp_external_curve_centers_tests)
    target_link_libraries(zima_cpp_exact_spline_contract_tests PRIVATE zima_document_core zima_kernel_occt TKBRep TKG3d TKTopAlgo nlohmann_json::nlohmann_json)
    add_test(NAME zima_cpp_exact_spline_contract_tests COMMAND zima_cpp_exact_spline_contract_tests)
    add_executable(zima_cpp_exact_spline_dialog_tests tests/exact_spline_dialog_tests.cpp app/file_dialog.cpp app/resource_icon.cpp app/sketch_bspline_properties_dialog.cpp app/import_options_dialog.cpp app/export_options_dialog.cpp)
    target_link_libraries(zima_cpp_exact_spline_dialog_tests PRIVATE zima_ui zima_viewer zima_sketcher zima_interchange Qt6::Widgets Qt6::Svg)
    # The tangent editor uses a QOpenGLWidget. Use a display-backed Qt
    # platform for its framebuffer checks, including on headless Linux.
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        find_program(ZIMA_XVFB_RUN xvfb-run)
    endif()
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND ZIMA_XVFB_RUN)
        add_test(NAME zima_cpp_exact_spline_dialog_tests
            COMMAND "${ZIMA_XVFB_RUN}" -a $<TARGET_FILE:zima_cpp_exact_spline_dialog_tests>)
        set_tests_properties(zima_cpp_exact_spline_dialog_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=xcb")
    else()
        add_test(NAME zima_cpp_exact_spline_dialog_tests COMMAND zima_cpp_exact_spline_dialog_tests)
        if(WIN32)
            set_tests_properties(zima_cpp_exact_spline_dialog_tests PROPERTIES ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}")
        endif()
    endif()
endif()

if(ZIMA_BUILD_TESTS)
    add_executable(zima_cpp_symbol_integration_tests tests/symbol_integration_tests.cpp)
    add_executable(zima_cpp_symbol_placement_tests tests/symbol_placement_tests.cpp)
    add_executable(zima_cpp_symbol_document_tests tests/symbol_document_tests.cpp)
    add_executable(zima_cpp_symbol_drawing_tests tests/symbol_drawing_tests.cpp)
    target_link_libraries(zima_cpp_symbol_drawing_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_symbol_drawing COMMAND zima_cpp_symbol_drawing_tests)
    target_link_libraries(zima_cpp_symbol_document_tests PRIVATE zima_workspace)
    add_test(NAME zima_cpp_symbol_document COMMAND zima_cpp_symbol_document_tests)
    target_link_libraries(zima_cpp_symbol_placement_tests PRIVATE zima_symbols)
    add_test(NAME zima_cpp_symbol_placement COMMAND zima_cpp_symbol_placement_tests)
    target_link_libraries(zima_cpp_symbol_integration_tests PRIVATE zima_workspace zima_symbols)
    add_test(NAME zima_cpp_symbol_integration COMMAND zima_cpp_symbol_integration_tests)
    set_tests_properties(zima_cpp_symbol_integration PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
endif()

if(ZIMA_BUILD_TESTS)
    add_executable(zima_cpp_profile_centerlines_tests tests/profile_centerlines_tests.cpp)
    add_executable(zima_cpp_feature_type_ui_tests tests/feature_type_ui_tests.cpp
        app/primitive_properties_dialog.cpp app/resource_icon.cpp app/zima_resources.qrc
        app/application_settings.cpp app/file_dialog.cpp)
    target_include_directories(zima_cpp_feature_type_ui_tests PRIVATE app)
    target_link_libraries(zima_cpp_feature_type_ui_tests PRIVATE
        zima_workspace zima_document_core zima_assembly zima_ui zima_viewer
        Qt6::Widgets Qt6::Svg nlohmann_json::nlohmann_json)
    set_target_properties(zima_cpp_feature_type_ui_tests PROPERTIES AUTORCC ON)
    add_test(NAME zima_cpp_feature_type_ui_contract COMMAND zima_cpp_feature_type_ui_tests)
    add_test(NAME zima_cpp_rotation_axis_controls_contract COMMAND zima_cpp_feature_type_ui_tests)
    set_tests_properties(zima_cpp_rotation_axis_controls_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT};ZIMA_VERIFY_ROTATION_AXIS_CONTROLS_ONLY=1"
        TIMEOUT 60 RUN_SERIAL TRUE)
    set_tests_properties(zima_cpp_feature_type_ui_contract PROPERTIES
        ENVIRONMENT "${ZIMA_GUI_TEST_ENVIRONMENT}")
    add_executable(zima_cpp_feature_parameters_tests tests/feature_parameters_tests.cpp)
    add_executable(zima_cpp_feature_rotation_axis_tests tests/feature_rotation_axis_tests.cpp)
    target_link_libraries(zima_cpp_feature_rotation_axis_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_feature_rotation_axis_tests COMMAND zima_cpp_feature_rotation_axis_tests)
    add_executable(zima_cpp_cylindrical_wrap_tests tests/cylindrical_wrap_tests.cpp)
    target_link_libraries(zima_cpp_cylindrical_wrap_tests PRIVATE zima_kernel_api)
    add_test(NAME zima_cpp_cylindrical_wrap COMMAND zima_cpp_cylindrical_wrap_tests)
    add_executable(zima_cpp_feature_up_to_parameters_tests tests/feature_up_to_parameters_tests.cpp)
    target_link_libraries(zima_cpp_feature_up_to_parameters_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_feature_up_to_parameters_tests COMMAND zima_cpp_feature_up_to_parameters_tests)
    add_executable(zima_cpp_feature_ordered_up_to_native_tests tests/feature_ordered_up_to_native_tests.cpp)
    target_link_libraries(zima_cpp_feature_ordered_up_to_native_tests PRIVATE zima_workspace zima_kernel_occt Qt6::Core TKTopAlgo)
    add_test(NAME zima_cpp_feature_ordered_up_to_native_tests COMMAND zima_cpp_feature_ordered_up_to_native_tests)
    add_executable(zima_unified_profile_tests tests/unified_profile_tests.cpp)
    target_link_libraries(zima_unified_profile_tests PRIVATE zima_workspace zima_kernel_occt)
    add_test(NAME zima_unified_profile_tests COMMAND zima_unified_profile_tests)
    add_executable(zima_cpp_feature_side_reversal_tests tests/feature_side_reversal_tests.cpp)
    add_executable(zima_cpp_feature_direction_command_tests tests/feature_direction_command_tests.cpp)
    target_link_libraries(zima_cpp_feature_direction_command_tests PRIVATE zima_command_host)
    add_test(NAME zima_cpp_feature_direction_command_tests COMMAND zima_cpp_feature_direction_command_tests)
    set_tests_properties(zima_cpp_feature_direction_command_tests PROPERTIES WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}/..")
    target_link_libraries(zima_cpp_feature_side_reversal_tests PRIVATE zima_workspace zima_kernel_occt TKTopAlgo)
    add_test(NAME zima_cpp_feature_side_reversal COMMAND zima_cpp_feature_side_reversal_tests)
    add_executable(zima_cpp_feature_draft_tests tests/feature_draft_tests.cpp)
    add_executable(zima_cpp_revolution_limit_tests tests/revolution_limit_tests.cpp)
    target_link_libraries(zima_cpp_revolution_limit_tests PRIVATE zima_workspace zima_document_core zima_kernel_occt Qt6::Core TKTopAlgo TKGeomAlgo)
    if(MSVC)
        target_link_options(zima_cpp_revolution_limit_tests PRIVATE /STACK:8388608)
    endif()
    add_test(NAME zima_cpp_revolution_limits COMMAND zima_cpp_revolution_limit_tests)
    target_link_libraries(zima_cpp_feature_draft_tests PRIVATE zima_document_core zima_kernel_occt)
    add_test(NAME zima_cpp_feature_draft COMMAND zima_cpp_feature_draft_tests)
    target_link_libraries(zima_cpp_feature_parameters_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_feature_parameters COMMAND zima_cpp_feature_parameters_tests)
    target_link_libraries(zima_cpp_profile_centerlines_tests PRIVATE zima_workspace zima_kernel_occt)
    add_test(NAME zima_cpp_profile_centerlines COMMAND zima_cpp_profile_centerlines_tests)
endif()

if(ZIMA_BUILD_TESTS)
    add_executable(zima_cpp_axis_extent_tests tests/axis_extent_tests.cpp)
    target_link_libraries(zima_cpp_axis_extent_tests PRIVATE zima_document_core)
    add_test(NAME zima_cpp_axis_extents COMMAND zima_cpp_axis_extent_tests)
endif()

if(ZIMA_BUILD_TESTS)
    add_executable(zima_cpp_construction_reference_tree_tests tests/construction_reference_tree_tests.cpp)
    target_link_libraries(zima_cpp_construction_reference_tree_tests PRIVATE zima_workspace zima_document_core zima_assembly Qt6::Widgets)
    add_test(NAME zima_cpp_construction_reference_tree_tests COMMAND zima_cpp_construction_reference_tree_tests)
    set_tests_properties(zima_cpp_construction_reference_tree_tests PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

if(ZIMA_BUILD_TESTS)
    add_executable(zima_desktop_integration_tests tests/desktop_integration_tests.cpp app/zima_resources.qrc)
    set_target_properties(zima_desktop_integration_tests PROPERTIES AUTORCC ON)
    target_link_libraries(zima_desktop_integration_tests PRIVATE zima_desktop_integration)
    if(WIN32)
        target_link_libraries(zima_desktop_integration_tests PRIVATE user32)
    endif()
    add_test(NAME zima_desktop_integration COMMAND zima_desktop_integration_tests)
    set_tests_properties(zima_desktop_integration PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endif()

# These focused verification tools own an isolated runtime so native library and
# presentation checks do not replace DLLs used by the running development app.
foreach(fastener_check_target zima_cpp_fastener_library_contract_tests zima_file_manager_ui_tests zima_cpp_ui_contract_tests zima_cpp_feature_direction_command_tests zima_cpp_mech_keyway_tests zima_cpp_mech_groove_tests zima_cpp_modeling_confirmation_tests)
    if(TARGET ${fastener_check_target})
        set_target_properties(${fastener_check_target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/fastener-runtime")
    endif()
endforeach()

foreach(controller_check_target zima_cpp_controller_input_tests zima_cpp_controller_camera_tests zima_cpp_origin_camera_tests)
    if(TARGET ${controller_check_target})
        set_target_properties(${controller_check_target} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/controller-runtime")
    endif()
endforeach()

if(WIN32 AND ZIMA_QT_SDK_ROOT)
    set_property(GLOBAL APPEND PROPERTY JOB_POOLS qt_runtime_link=1)
    # vcpkg still supplies OCCT and other native libraries. Its app-local step
    # runs first; overwrite every referenced Qt runtime/plugin from the one
    # explicitly selected kit, including test executables in the same directory.
    get_property(qt_deploy_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
    foreach(qt_deploy_target IN LISTS qt_deploy_targets)
        get_target_property(qt_deploy_type ${qt_deploy_target} TYPE)
        if(qt_deploy_type STREQUAL "EXECUTABLE")
            set_property(TARGET ${qt_deploy_target} PROPERTY JOB_POOL_LINK qt_runtime_link)
            add_custom_command(TARGET ${qt_deploy_target} POST_BUILD
                COMMAND ${CMAKE_COMMAND}
                    "-DQT_SDK=${ZIMA_QT_SDK_ROOT}"
                    "-DQT_CONFIGURATION=$<IF:$<CONFIG:Debug>,--debug,--release>"
                    "-DTARGET_DIRECTORY=$<TARGET_FILE_DIR:${qt_deploy_target}>"
                    "-DTARGET_EXECUTABLE=$<TARGET_FILE:${qt_deploy_target}>"
                    -P "${CMAKE_CURRENT_SOURCE_DIR}/../tools/deploy-qt-sdk.cmake")
        endif()
    endforeach()
endif()
