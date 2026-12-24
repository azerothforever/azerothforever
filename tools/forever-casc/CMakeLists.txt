cmake_minimum_required(VERSION 3.16)
project(forever_casc_probe LANGUAGES C CXX)

include(FetchContent)
# Independent, opt-in tool. The existing AzerothCore build does not fetch CascLib.
set(CASC_BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)
set(CASC_BUILD_STATIC_LIB ON CACHE BOOL "" FORCE)
set(CASC_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(CASC_UNICODE OFF CACHE BOOL "" FORCE)
FetchContent_Declare(casclib
  GIT_REPOSITORY https://github.com/ladislav-zezula/CascLib.git
  GIT_TAG 52f2edcfad3bf8ba5d88154ae6a1b79348fbe779
)
FetchContent_MakeAvailable(casclib)

add_library(forever_wdc5 STATIC Wdc5.cpp Terrain.cpp)
target_compile_features(forever_wdc5 PUBLIC cxx_std_20)
if (TARGET g3dlib)
  target_compile_definitions(forever_wdc5 PUBLIC FOREVER_NATIVE_G3D)
  target_link_libraries(forever_wdc5 PUBLIC g3dlib)
endif()
add_executable(forever_casc_probe main.cpp)
target_compile_features(forever_casc_probe PRIVATE cxx_std_20)
target_link_libraries(forever_casc_probe PRIVATE casc_static forever_wdc5)

add_executable(forever_liquid_query liquid_query.cpp)
target_link_libraries(forever_liquid_query PRIVATE forever_wdc5)

enable_testing()
add_executable(forever_wdc5_test test_wdc5.cpp)
target_link_libraries(forever_wdc5_test PRIVATE forever_wdc5)
add_test(NAME wdc5_reader COMMAND forever_wdc5_test)

add_executable(forever_terrain_test test_terrain.cpp)
target_link_libraries(forever_terrain_test PRIVATE forever_wdc5)
add_test(NAME terrain_reader COMMAND forever_terrain_test)

if (TARGET common AND TARGET g3dlib)
  add_executable(forever_runtime_probe runtime_probe.cpp
    ${CMAKE_SOURCE_DIR}/src/server/game/Grids/GridTerrainData.cpp)
  target_include_directories(forever_runtime_probe PRIVATE ${CMAKE_SOURCE_DIR}/src/server/game/Grids)
  target_link_libraries(forever_runtime_probe PRIVATE common acore-core-interface forever_wdc5)
endif()
