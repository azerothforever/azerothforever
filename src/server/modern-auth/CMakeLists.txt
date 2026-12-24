find_package(Protobuf CONFIG REQUIRED)
set(FOREVER_SHARED_NETWORK ${CMAKE_CURRENT_SOURCE_DIR}/../shared/Network)
protobuf_generate(LANGUAGE cpp APPEND_PATH OUT_VAR BNET_PROTO_SOURCES PROTOS ${CMAKE_CURRENT_SOURCE_DIR}/bnet_connect.proto)
add_library(forever_bnet_connect STATIC ConnectService.cpp ${BNET_PROTO_SOURCES})
target_compile_features(forever_bnet_connect PUBLIC cxx_std_20)
target_include_directories(forever_bnet_connect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
    ${FOREVER_SHARED_NETWORK})
target_link_libraries(forever_bnet_connect PUBLIC protobuf::libprotobuf)

if (FOREVER_BNET_SESSION_TESTS)
    find_package(OpenSSL REQUIRED)
    find_package(Threads REQUIRED)
    protobuf_generate(LANGUAGE cpp APPEND_PATH OUT_VAR BNET_AUTH_V2_SOURCES
        PROTOS ${CMAKE_CURRENT_SOURCE_DIR}/bnet_auth_v2.proto)
    add_library(forever_bnet_session STATIC ModernBnetSession.cpp OpaqueToken.cpp LoginTicketStore.cpp
        Srp2.cpp LocalLoginService.cpp ${BNET_AUTH_V2_SOURCES})
    target_compile_features(forever_bnet_session PUBLIC cxx_std_20)
    target_include_directories(forever_bnet_session PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../shared/Realms)
    target_link_libraries(forever_bnet_session PUBLIC forever_bnet_connect OpenSSL::Crypto Threads::Threads)
endif()
