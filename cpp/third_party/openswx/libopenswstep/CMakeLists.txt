# SPDX-License-Identifier: MIT
# Copyright (c) 2026 openswx contributors
cmake_minimum_required(VERSION 3.20)
project(openswstep VERSION 0.1.0 LANGUAGES CXX)

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
  include(CTest)
endif()
if(NOT TARGET openswx)
  add_subdirectory(../libopenswx ${CMAKE_CURRENT_BINARY_DIR}/openswx-build)
endif()
if(NOT TARGET openparasolid)
  add_subdirectory(../libopenparasolid ${CMAKE_CURRENT_BINARY_DIR}/openparasolid-build)
endif()

set(OPENSWSTEP_GENERATED_INCLUDE_DIR ${CMAKE_CURRENT_BINARY_DIR}/generated_include)
configure_file(include/openswstep/version.h.in
  ${OPENSWSTEP_GENERATED_INCLUDE_DIR}/openswstep/version.h @ONLY)
add_library(openswstep STATIC src/analytic_patch.cc src/assembly.cc src/assembly_bodies.cc src/implicit_section.cc src/export.cc src/intersection_circle.cc src/step_writer.cc src/hidden_bodies.cc src/part_colour.cc src/planar_boundary.cc src/convex_boundary.cc src/simple_boundary.cc src/spline_intersection.cc src/spline_sweep.cc src/variable_sweep.cc src/swept_intersection.cc src/rational_graph.cc src/strip_pcurve.cc src/rational_integral.cc src/curved_hole.cc src/conic_boundary.cc src/torus_boundary.cc src/torus_meridian.cc src/spun_torus.cc src/spun_ellipse.cc src/spun_sphere.cc src/tolerant_circle.cc src/tolerant_cylinder.cc src/tolerant_spline.cc src/sphere_boundary.cc src/cylinder_patch.cc src/cylinder_band.cc src/cone_patch.cc src/annular_boundary.cc src/nurbs_patch.cc src/nurbs_wire.cc src/surface_curve.cc src/blend_edge.cc src/blend_surface.cc src/nurbs_region.cc src/body_writer.cc src/source.cc)
target_compile_features(openswstep PUBLIC cxx_std_20)
target_include_directories(openswstep PUBLIC
  $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
  $<BUILD_INTERFACE:${OPENSWSTEP_GENERATED_INCLUDE_DIR}>
  $<INSTALL_INTERFACE:include>)
target_link_libraries(openswstep PUBLIC openswx openparasolid)
target_compile_options(openswstep PRIVATE
  $<$<CXX_COMPILER_ID:GNU,Clang>:-Wall -Wextra -Wpedantic -Wconversion -Wshadow -fno-exceptions>
  $<$<CXX_COMPILER_ID:MSVC>:/W4 /permissive- /utf-8>)

option(OPENSWSTEP_BUILD_TOOLS "Build the swx2step command-line tool" ON)
if(OPENSWSTEP_BUILD_TOOLS)
  add_executable(swx2step tools/swx2step.cc)
  target_link_libraries(swx2step PRIVATE openswstep)
  install(TARGETS swx2step RUNTIME DESTINATION bin)
endif()

if(BUILD_TESTING)
  find_package(ZLIB REQUIRED)
  if(NOT TARGET GTest::gtest_main)
    find_package(GTest REQUIRED)
  endif()
  add_executable(libopenswstep_tests tests/assembly_test.cc tests/export_test.cc tests/implicit_section_test.cc tests/nurbs_patch_test.cc tests/surface_curve_test.cc tests/blend_edge_test.cc tests/blend_surface_test.cc tests/nurbs_region_test.cc tests/spline_boundary_test.cc tests/spline_intersection_test.cc tests/tolerant_cylinder_test.cc tests/swept_intersection_test.cc tests/rational_strip_test.cc)
  target_link_libraries(libopenswstep_tests PRIVATE openswstep GTest::gtest_main ZLIB::ZLIB)
  include(GoogleTest)
  gtest_discover_tests(libopenswstep_tests)
  set(OPENSWSTEP_OCCT_PYTHON "" CACHE FILEPATH "Optional Python interpreter with OCP for independent STEP round-trip tests")
  if(OPENSWSTEP_OCCT_PYTHON)
    add_executable(openswstep_tolerant_cylinder_fixture tests/tolerant_cylinder_export.cc)
    target_link_libraries(openswstep_tolerant_cylinder_fixture PRIVATE openswstep)
    add_executable(openswstep_roundtrip_fixtures tests/roundtrip_fixtures.cc)
    target_link_libraries(openswstep_roundtrip_fixtures PRIVATE openswstep)
    add_test(NAME openswstep_occt_roundtrip
      COMMAND ${OPENSWSTEP_OCCT_PYTHON} ${CMAKE_CURRENT_SOURCE_DIR}/tests/occt_roundtrip.py
              $<TARGET_FILE:openswstep_roundtrip_fixtures>)
  endif()
endif()
install(TARGETS openswstep EXPORT openswstepTargets ARCHIVE DESTINATION lib)
install(DIRECTORY include/ DESTINATION include PATTERN "*.in" EXCLUDE)
install(FILES ${OPENSWSTEP_GENERATED_INCLUDE_DIR}/openswstep/version.h DESTINATION include/openswstep)
install(FILES LICENSE DESTINATION share/openswstep)
