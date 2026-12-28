# SPDX-License-Identifier: MIT
# Copyright (c) 2026 openswx contributors

cmake_minimum_required(VERSION 3.20)
project(openswx VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT TARGET openparasolid)
  add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/../libopenparasolid
                   ${CMAKE_CURRENT_BINARY_DIR}/openparasolid-build)
endif()

find_package(ZLIB REQUIRED)
find_package(pugixml CONFIG REQUIRED)

set(OPENSWX_GENERATED_INCLUDE_DIR
    "${CMAKE_CURRENT_BINARY_DIR}/generated_include")
file(MAKE_DIRECTORY "${OPENSWX_GENERATED_INCLUDE_DIR}/openswx")
configure_file(
  "${CMAKE_CURRENT_SOURCE_DIR}/include/openswx/version.h.in"
  "${OPENSWX_GENERATED_INCLUDE_DIR}/openswx/version.h"
  @ONLY
)

add_library(openswx STATIC
  src/container.cc
  src/container_editor.cc
  src/document.cc
  src/property_editor.cc
  src/reference_editor.cc
  src/third_party_editor.cc
  src/mates.cc
  src/saved_geometry.cc
  src/saved_geometry_history.cc
  src/drawing_appearance.cc
  src/drawing_area_fill.cc
  src/drawing_face_edges.cc
  src/drawing_broken_view.cc
  src/drawing_detail_outline.cc
  src/drawing_section_edges.cc
  src/drawing_balloon_geometry.cc
  src/drawing_display_list_geometry.cc
  src/drawing_dimension_geometry.cc
  src/drawing_face_tessellation.cc
  src/drawing_geometry.cc
  src/drawing_hidden_line_geometry.cc
  src/drawing_metafile.cc
  src/drawing_ole_items.cc
  src/drawing_sheet_format_geometry.cc
  src/drawing_sheet_geometry.cc
  src/drawing_view_geometry.cc
  src/drawing_weldment_table_geometry.cc
  src/drawing_section_hatch.cc
  src/drawing_probe.cc
  src/svg_writer.cc
  src/internal/decompressor.cc
  src/internal/file_writer.cc
  src/internal/modern_parser.cc
  src/internal/ole2_parser.cc
  src/internal/oleps_reader.cc
  src/internal/reference_reader.cc
  src/internal/xml_readers.cc
  src/internal/sheet_name_reader.cc
  src/internal/compound_file.cc
  src/internal/typed_property.cc
  src/internal/utf16.cc
  src/internal/xml_text.cc
)

target_include_directories(openswx
  PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<BUILD_INTERFACE:${OPENSWX_GENERATED_INCLUDE_DIR}>
    $<INSTALL_INTERFACE:include>
  PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(openswx
  PRIVATE
    openparasolid
    ZLIB::ZLIB
    pugixml::pugixml
)

target_compile_options(openswx PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:
    -Wall -Wextra -Wpedantic -Wconversion -Wshadow>
  $<$<CXX_COMPILER_ID:MSVC>:
    /W4 /permissive- /utf-8>
)

if(BUILD_TESTING)
  if(NOT TARGET GTest::gtest_main)
    find_package(GTest REQUIRED)
  endif()
  add_executable(libopenswx_tests
    tests/container_test.cc
    tests/container_editor_test.cc
    tests/property_editor_test.cc
    tests/reference_editor_test.cc
    tests/third_party_editor_test.cc
    tests/saved_geometry_test.cc
    tests/saved_geometry_history_test.cc
    tests/cmgrhdr_reader_test.cc
    tests/decompressor_test.cc
    tests/document_test.cc
    tests/drawing_geometry_test.cc
    tests/drawing_area_fill_test.cc
    tests/drawing_face_edges_test.cc
    tests/drawing_broken_view_test.cc
    tests/drawing_detail_outline_test.cc
    tests/drawing_metafile_test.cc
    tests/drawing_ole_items_test.cc
    tests/drawing_section_edges_test.cc
    tests/drawing_probe_test.cc
    tests/drawing_section_hatch_test.cc
    tests/drawing_shading_test.cc
    tests/drawing_view_geometry_test.cc
    tests/mates_test.cc
    tests/modern_parser_test.cc
    tests/ole2_parser_test.cc
    tests/oleps_reader_test.cc
    tests/xml_readers_test.cc
    tests/reference_reader_test.cc
    tests/svg_writer_test.cc
  )
  target_include_directories(libopenswx_tests PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/src
  )
  target_link_libraries(libopenswx_tests PRIVATE
    openswx
    openparasolid
    GTest::gtest_main
    ZLIB::ZLIB
  )
  include(GoogleTest)
  gtest_discover_tests(libopenswx_tests)
endif()

# Optional: install targets for use as a sub-project.
install(TARGETS openswx EXPORT openswxTargets ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include)
