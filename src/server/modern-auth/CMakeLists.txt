find_package(Protobuf CONFIG REQUIRED)
set(FOREVER_SHARED_NETWORK ${CMAKE_CURRENT_SOURCE_DIR}/../shared/Network)
protobuf_generate(LANGUAGE cpp APPEND_PATH OUT_VAR BNET_PROTO_SOURCES PROTOS ${CMAKE_CURRENT_SOURCE_DIR}/bnet_connect.proto)
add_library(forever_bnet_connect STATIC ConnectService.cpp ${BNET_PROTO_SOURCES})
target_compile_features(forever_bnet_connect PUBLIC cxx_std_20)
target_include_directories(forever_bnet_connect PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR}
    ${FOREVER_SHARED_NETWORK})
target_link_libraries(forever_bnet_connect PUBLIC protobuf::libprotobuf)

if (FOREVER_BNET_SESSION_TESTS OR FOREVER_BNET_SERVER)
    find_package(OpenSSL REQUIRED)
    find_package(Threads REQUIRED)
    find_package(Boost REQUIRED COMPONENTS json)
    if (TARGET zlib)
        set(FOREVER_REALM_ZLIB zlib)
    else()
        find_package(ZLIB QUIET)
        if (TARGET ZLIB::ZLIB)
            set(FOREVER_REALM_ZLIB ZLIB::ZLIB)
        else()
            # Existing repository zlib sources, for standalone Windows protocol builds without a system SDK.
            enable_language(C)
            set(FOREVER_ZLIB_SOURCE ${CMAKE_CURRENT_SOURCE_DIR}/../../../deps/zlib)
            add_library(forever_realm_zlib STATIC
                ${FOREVER_ZLIB_SOURCE}/adler32.c ${FOREVER_ZLIB_SOURCE}/compress.c
                ${FOREVER_ZLIB_SOURCE}/crc32.c ${FOREVER_ZLIB_SOURCE}/deflate.c
                ${FOREVER_ZLIB_SOURCE}/infback.c ${FOREVER_ZLIB_SOURCE}/inffast.c
                ${FOREVER_ZLIB_SOURCE}/inflate.c ${FOREVER_ZLIB_SOURCE}/inftrees.c
                ${FOREVER_ZLIB_SOURCE}/trees.c ${FOREVER_ZLIB_SOURCE}/uncompr.c ${FOREVER_ZLIB_SOURCE}/zutil.c)
            target_include_directories(forever_realm_zlib PUBLIC ${FOREVER_ZLIB_SOURCE})
            set(FOREVER_REALM_ZLIB forever_realm_zlib)
        endif()
    endif()
    protobuf_generate(LANGUAGE cpp APPEND_PATH OUT_VAR BNET_AUTH_V2_SOURCES
        PROTOS ${CMAKE_CURRENT_SOURCE_DIR}/bnet_auth_v2.proto ${CMAKE_CURRENT_SOURCE_DIR}/bnet_game_utilities_v2.proto)
    add_library(forever_bnet_session STATIC ModernBnetSession.cpp OpaqueToken.cpp LoginTicketStore.cpp
        Srp2.cpp LocalLoginService.cpp ModernRealmCatalog.cpp ModernGameUtilities.cpp ${BNET_AUTH_V2_SOURCES})
    target_compile_features(forever_bnet_session PUBLIC cxx_std_20)
    target_include_directories(forever_bnet_session PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}
        ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR}/../shared/Realms)
    target_link_libraries(forever_bnet_session PUBLIC forever_bnet_connect OpenSSL::Crypto Threads::Threads Boost::json ${FOREVER_REALM_ZLIB})
endif()


if (FOREVER_BNET_SERVER)
    find_package(Boost REQUIRED COMPONENTS json)
    set(FOREVER_MYSQL_ROOT "C:/mysql" CACHE PATH "Explicit MySQL 8 SDK for modern auth")
    find_path(FOREVER_MYSQL_INCLUDE mysql.h PATHS "${FOREVER_MYSQL_ROOT}/include" NO_DEFAULT_PATH REQUIRED)
    find_library(FOREVER_MYSQL_LIBRARY NAMES libmysql mysqlclient PATHS "${FOREVER_MYSQL_ROOT}/lib" NO_DEFAULT_PATH REQUIRED)
    add_executable(bnetserver ModernBnetServer.cpp ModernServerOptions.cpp ModernAuthRepository.cpp
        LocalLoginHttp.cpp LoginHttpsConnection.cpp ${FOREVER_SHARED_NETWORK}/BnetRpcConnection.cpp
        ${FOREVER_SHARED_NETWORK}/BnetRpcFrame.cpp)
    target_compile_features(bnetserver PRIVATE cxx_std_20)
    target_compile_definitions(bnetserver PRIVATE BOOST_ALL_NO_LIB BOOST_ASIO_NO_DEPRECATED)
    target_include_directories(bnetserver PRIVATE ${FOREVER_MYSQL_INCLUDE})
    target_link_libraries(bnetserver PRIVATE forever_bnet_session Boost::headers Boost::json OpenSSL::SSL
        OpenSSL::Crypto Threads::Threads ${FOREVER_MYSQL_LIBRARY})
    if (WIN32)
        target_compile_definitions(bnetserver PRIVATE NOMINMAX _WIN32_WINNT=0x0A00 _CRT_SECURE_NO_WARNINGS)
        target_link_libraries(bnetserver PRIVATE ws2_32 mswsock)
    endif()
endif()
