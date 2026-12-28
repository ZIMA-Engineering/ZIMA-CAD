# This package is private to the bundled reader.
if(NOT TARGET pugixml::pugixml)
    add_library(zima_swx_xml STATIC "${CMAKE_CURRENT_LIST_DIR}/src/pugixml.cpp")
    target_include_directories(zima_swx_xml PUBLIC "${CMAKE_CURRENT_LIST_DIR}/src")
    add_library(pugixml::pugixml ALIAS zima_swx_xml)
endif()
