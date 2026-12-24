find_package(Protobuf CONFIG REQUIRED)
set(FOREVER_SHARED_NETWORK ${CMAKE_CURRENT_SOURCE_DIR}/../shared/Network)
protobuf_generate(LANGUAGE cpp APPEND_PATH OUT_VAR BNET_PROTO_SOURCES PROTOS ${CMAKE_CURRENT_SOURCE_DIR}/bnet_connect.proto)
add_library(forever_bnet_connect STATIC ConnectService.cpp ${BNET_PROTO_SOURCES})
target_compile_features(forever_bnet_connect PUBLIC cxx_std_20)
target_include_directories(forever_bnet_connect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
    ${FOREVER_SHARED_NETWORK})
target_link_libraries(forever_bnet_connect PUBLIC protobuf::libprotobuf)
