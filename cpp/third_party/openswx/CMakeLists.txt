# Build the isolated SolidWorks reader with the same compiler, CRT and
# zlib as the host. Keep upstream options and package lookup in this scope.
set(BUILD_TESTING OFF)
set(OPENPARASOLID_BUILD_TOOLS OFF)
set(OPENSWSTEP_BUILD_TOOLS ON)
set(pugixml_DIR "${CMAKE_CURRENT_SOURCE_DIR}/pugixml")
add_subdirectory(libopenswstep sw)
# The importer looks next to the executable, independent of the working
# directory. Honour the local development runtime override as well.
if(NOT CMAKE_RUNTIME_OUTPUT_DIRECTORY)
    set_target_properties(swx2step PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
endif()
# The upstream CLI takes narrow argv. Use UTF-8 for paths to Assemblies
# and their external references, without changing the host's code page.
if(MSVC)
    target_sources(swx2step PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/swx2step.manifest")
endif()
