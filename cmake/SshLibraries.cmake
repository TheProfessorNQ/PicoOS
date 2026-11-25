# Build the locked crypto and protocol sources without the Pico firmware runtime.
get_filename_component(ssh_root "${CMAKE_CURRENT_LIST_DIR}/.." ABSOLUTE)
file(READ "${ssh_root}/dependencies.lock.json" ssh_lock)
string(JSON ssh_path GET "${ssh_lock}" local_dependencies libssh2 install_directory)
string(JSON sdk_path GET "${ssh_lock}" local_dependencies pico_sdk install_directory)
set(ssh_path "${ssh_root}/${ssh_path}")
set(mbed "${ssh_root}/${sdk_path}/lib/mbedtls")
set(config "${ssh_root}/firmware/src/third_party/libssh2")
if(NOT EXISTS "${ssh_path}/include/libssh2.h" OR
   NOT EXISTS "${mbed}/library/aes.c")
    message(FATAL_ERROR "SSH Terminal needs the pinned sources. Run scripts/bootstrap.ps1.")
endif()

# Read the pinned upstream manifests, without configuring their hosted targets.
file(READ "${mbed}/library/CMakeLists.txt" mbed_manifest)
string(REGEX MATCH "set\\(src_crypto[^)]*\\)" mbed_crypto "${mbed_manifest}")
string(REGEX MATCHALL "[A-Za-z0-9_]+\\.c" mbed_sources "${mbed_crypto}")
if(NOT mbed_sources)
    message(FATAL_ERROR "Could not read the pinned Mbed TLS crypto source list")
endif()
list(TRANSFORM mbed_sources PREPEND "${mbed}/library/")
set(ssh_sources
    agent.c bcrypt_pbkdf.c chacha.c channel.c cipher-chachapoly.c comp.c
    crypt.c global.c hostkey.c keepalive.c kex.c knownhost.c mac.c mbedtls.c
    misc.c packet.c pem.c poly1305.c publickey.c scp.c session.c sftp.c transport.c
    userauth.c userauth_kbd_packet.c version.c)
list(TRANSFORM ssh_sources PREPEND "${ssh_path}/src/")
include("${CMAKE_CURRENT_LIST_DIR}/Libssh2Keepalive.cmake")
picoos_libssh2_keepalive("${ssh_path}" ssh_keepalive_source)
list(REMOVE_ITEM ssh_sources "${ssh_path}/src/keepalive.c")
list(APPEND ssh_sources "${ssh_keepalive_source}")

add_library(picoos_ssh_crypto STATIC ${mbed_sources}
    "${ssh_root}/firmware/src/lab/mbedtls_entropy_bridge.cpp")
add_library(picoos_ssh_libraries STATIC ${ssh_sources})
target_link_libraries(picoos_ssh_libraries PUBLIC picoos_ssh_crypto)
target_include_directories(picoos_ssh_libraries SYSTEM PUBLIC "${ssh_path}/include")
target_include_directories(picoos_ssh_libraries PRIVATE
    "${ssh_path}/src" "${config}")
target_include_directories(picoos_ssh_crypto SYSTEM PUBLIC "${mbed}/include")
target_include_directories(picoos_ssh_crypto PUBLIC "${ssh_root}/firmware/src"
    PRIVATE "${mbed}/library" "${ssh_root}/sdk/include")
target_compile_definitions(picoos_ssh_libraries PRIVATE
    HAVE_CONFIG_H LIBSSH2_MBEDTLS LIBSSH2_NO_DEPRECATED)
target_compile_definitions(picoos_ssh_crypto PUBLIC
    MBEDTLS_CONFIG_FILE="third_party/libssh2/mbedtls_config.h" PICOOS_SSH_APP=1)
if(WIN32)
    target_compile_definitions(picoos_ssh_libraries PUBLIC NOMINMAX WIN32_LEAN_AND_MEAN)
    target_compile_definitions(picoos_ssh_libraries PRIVATE
        _CRT_SECURE_NO_WARNINGS _WINSOCK_DEPRECATED_NO_WARNINGS)
    target_compile_definitions(picoos_ssh_crypto PRIVATE _CRT_SECURE_NO_WARNINGS)
    target_link_libraries(picoos_ssh_libraries PUBLIC ws2_32)
else()
    # The pinned backend references a file loader even in the password build.
    target_compile_options(picoos_ssh_libraries PRIVATE
        -include "${ssh_root}/apps/ssh-terminal/src/device_crypto.h")
    foreach(target IN ITEMS picoos_ssh_libraries picoos_ssh_crypto)
        target_compile_options(${target} PRIVATE ${PICOOS_APP_ARCH_FLAGS}
            -Os -ffunction-sections -fdata-sections -fno-unwind-tables
            -fno-asynchronous-unwind-tables
            $<$<COMPILE_LANGUAGE:CXX>:-fno-exceptions>)
    endforeach()
endif()
