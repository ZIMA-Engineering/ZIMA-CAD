# Shared adapter. Only the diagnostic tool and fixtures are test-only.
add_library(zima_proe_neutral STATIC reader.cpp solid.cpp)
target_include_directories(zima_proe_neutral PUBLIC .)
target_link_libraries(zima_proe_neutral PUBLIC TKernel TKMath TKG2d TKG3d TKBRep TKTopAlgo TKGeomBase TKGeomAlgo)

if(NOT ZIMA_BUILD_TESTS)
    return()
endif()
enable_testing()
add_executable(zima_neu_probe probe.cpp)
target_link_libraries(zima_neu_probe PRIVATE zima_proe_neutral TKDESTEP TKXSBase Qt6::Core nlohmann_json::nlohmann_json)

add_executable(zima_cpp_proe_neutral_tests tests.cpp)
target_link_libraries(zima_cpp_proe_neutral_tests PRIVATE zima_proe_neutral)
add_test(NAME zima_cpp_proe_neutral_tests COMMAND zima_cpp_proe_neutral_tests)
