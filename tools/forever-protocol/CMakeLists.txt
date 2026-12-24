cmake_minimum_required(VERSION 3.16)
project(forever_protocol_tests LANGUAGES CXX)

enable_testing()
set(FOREVER_NETWORK_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src/server/shared/Network)
add_executable(forever_bnet_frame_test test_bnet_frame.cpp ${FOREVER_NETWORK_DIR}/BnetRpcFrame.cpp)
target_compile_features(forever_bnet_frame_test PRIVATE cxx_std_20)
target_include_directories(forever_bnet_frame_test PRIVATE ${FOREVER_NETWORK_DIR})
add_test(NAME bnet_rpc_frame COMMAND forever_bnet_frame_test)
