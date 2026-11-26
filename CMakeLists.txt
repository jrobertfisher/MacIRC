cmake_minimum_required(VERSION 3.15)
project(MacIRC C)

set(CMAKE_C_STANDARD 99)
# mbedTLS (MacShell's fork) with MacIRC's settings, in 68020 code: TLS needs
# 32-bit multiply, and MacIRC checks for a 68020 before using it
# a debug build writes debug.log next to the application
option(MACIRC_DEBUG "write debug.log" OFF)
if(MACIRC_DEBUG)
    add_compile_definitions(MACIRC_DEBUG)
endif()
# source paths in the program (assertions) as "./...", not where it was built
add_compile_options("-ffile-prefix-map=${CMAKE_CURRENT_SOURCE_DIR}=.")
add_compile_definitions("MBEDTLS_USER_CONFIG_FILE=\"${CMAKE_CURRENT_SOURCE_DIR}/macirc_mbedtls_config.h\"")
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(UNSAFE_BUILD ON CACHE BOOL "" FORCE)
add_subdirectory(mbedtls)
foreach(lib mbedcrypto mbedx509 mbedtls)
    target_compile_options(${lib} PRIVATE -mcpu=68020 -O2 -ffunction-sections)
endforeach()
# classic Mac OS has no POSIX directories: a stand-in <dirent.h>
target_include_directories(mbedx509 BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/compat)

add_application(MacIRC
    main.c chatter.c focusable.c irc.c settings.c tcp.c utf8.c util.c
    strnatcmp.c resolve.c mpwstubs.c debuglog.c
    tls.c pin.c macentropy.c inputline.c userlist.c prefs.c sounds.c dcc.c winpos.c snapdrag.c fkeys.c chanadmin.c oper.c conns.c secret.c lists.c
    macirc.r
    CREATOR MIRC
)
# macirc.r includes these, which Retro68 doesn't know: rebuild the
# resources when they change too
# the application is called "Mac#IRC" on the Mac (a CMake target can't be)
add_custom_command(TARGET MacIRC_APPL POST_BUILD
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/mb_rename.py
        ${CMAKE_CURRENT_BINARY_DIR}/MacIRC.bin "Mac#IRC"
    COMMAND python3 ${CMAKE_CURRENT_SOURCE_DIR}/tools/scrub_paths.py
        ${CMAKE_CURRENT_BINARY_DIR}/MacIRC.bin)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/macirc.r.rsrc.bin APPEND
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/prefs_ui.r ${CMAKE_CURRENT_SOURCE_DIR}/icons.r)
# THINK C included the whole Toolbox in every file; macheaders.h does the
# same. Wallops' code is as THINK C allowed: relax two newer GCC checks.
set_source_files_properties(main.c chatter.c focusable.c irc.c settings.c tcp.c utf8.c util.c
    strnatcmp.c resolve.c mpwstubs.c debuglog.c pin.c inputline.c userlist.c prefs.c sounds.c dcc.c winpos.c snapdrag.c fkeys.c chanadmin.c oper.c conns.c lists.c
    PROPERTIES COMPILE_OPTIONS "-include;${CMAKE_CURRENT_SOURCE_DIR}/macheaders.h;-Wno-incompatible-pointer-types;-Wno-int-conversion")
# tls.c and macentropy.c call mbedTLS (68020 code)
set_source_files_properties(tls.c macentropy.c secret.c PROPERTIES COMPILE_OPTIONS "-mcpu=68020")
target_compile_options(MacIRC PRIVATE -ffunction-sections -Os)
target_link_libraries(MacIRC KeychainLib mbedtls mbedx509 mbedcrypto OpenTransportApp OpenTransport OpenTptInet)
set_target_properties(MacIRC PROPERTIES LINK_FLAGS "-Wl,-gc-sections")
