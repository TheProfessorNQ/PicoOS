# Build the pinned libssh2 source as an embedded static library.  The upstream
# CMake project expects a hosted socket and package-discovery environment; the
# PicoOS lab instead supplies custom byte-stream callbacks and the Pico SDK's
# pinned mbedTLS sources.

if(NOT LIBSSH2_PATH OR NOT EXISTS "${LIBSSH2_PATH}/include/libssh2.h")
    message(FATAL_ERROR "PICOOS_LAB_SSH requires a valid LIBSSH2_PATH")
endif()
file(TO_CMAKE_PATH "${LIBSSH2_PATH}" LIBSSH2_PATH)

set(PICOOS_LIBSSH2_SOURCES
    agent.c
    bcrypt_pbkdf.c
    chacha.c
    channel.c
    cipher-chachapoly.c
    comp.c
    crypt.c
    global.c
    hostkey.c
    keepalive.c
    kex.c
    knownhost.c
    libgcrypt.c
    mac.c
    mbedtls.c
    misc.c
    openssl.c
    os400qc3.c
    packet.c
    pem.c
    poly1305.c
    publickey.c
    scp.c
    session.c
    sftp.c
    transport.c
    userauth.c
    userauth_kbd_packet.c
    version.c
    wincng.c
)
list(TRANSFORM PICOOS_LIBSSH2_SOURCES PREPEND "${LIBSSH2_PATH}/src/")
include("${CMAKE_CURRENT_LIST_DIR}/../../cmake/Libssh2Keepalive.cmake")
picoos_libssh2_keepalive("${LIBSSH2_PATH}" PICOOS_SSH_KEEPALIVE_SOURCE)
list(REMOVE_ITEM PICOOS_LIBSSH2_SOURCES "${LIBSSH2_PATH}/src/keepalive.c")
list(APPEND PICOOS_LIBSSH2_SOURCES "${PICOOS_SSH_KEEPALIVE_SOURCE}")

add_library(picoos_libssh2 STATIC ${PICOOS_LIBSSH2_SOURCES})
target_include_directories(picoos_libssh2
    PUBLIC "${LIBSSH2_PATH}/include"
    PRIVATE
        "${LIBSSH2_PATH}/src"
        "${CMAKE_CURRENT_LIST_DIR}/../src/third_party/libssh2"
)
target_compile_definitions(picoos_libssh2 PRIVATE
    HAVE_CONFIG_H=1
    LIBSSH2_MBEDTLS=1
    LIBSSH2_NO_DEPRECATED=1
)
target_compile_options(picoos_libssh2 PRIVATE
    -Wno-cast-qual
    -Wno-conversion
    -Wno-pedantic
    -Wno-sign-conversion
    -Wno-unused-parameter
)
target_link_libraries(picoos_libssh2 PRIVATE pico_mbedtls_headers)

