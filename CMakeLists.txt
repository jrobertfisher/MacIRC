cmake_minimum_required(VERSION 3.15)
project(MacIRC C)

set(CMAKE_C_STANDARD 99)
option(MACIRC_DEBUG "write MacIRC Debug Log" OFF)
if(MACIRC_DEBUG)
    add_compile_definitions(MACIRC_DEBUG)
endif()

add_application(MacIRC
    main.c chatter.c focusable.c http.c irc.c settings.c tcp.c utf8.c util.c
    strnatcmp.c resolve.c mpwstubs.c debuglog.c
    wallops.r macirc.r
    CREATOR MIRC
)
set_target_properties(MacIRC PROPERTIES COMPILE_OPTIONS "-ffunction-sections;-Os;-Wno-incompatible-pointer-types;-Wno-int-conversion;-include;${CMAKE_CURRENT_SOURCE_DIR}/macheaders.h")
target_link_libraries(MacIRC OpenTransportApp OpenTransport OpenTptInet)
set_target_properties(MacIRC PROPERTIES LINK_FLAGS "-Wl,-gc-sections")
