cmake_minimum_required(VERSION 3.16)
project(goodbyedpi_engine C RC)

set(CMAKE_C_STANDARD 11)
set(ENGINE_VERSION "0.0.0" CACHE STRING "Version written into the program")
string(REPLACE "." "," ENGINE_VERSION_NUM "${ENGINE_VERSION},0")

set(SHARED src/tls.c src/shape.c src/quic.c src/desync.c src/fake.c src/guard.c src/dnsfb.c
    src/socks5.c src/plat.c)
add_library(core STATIC ${SHARED} src/loop.c src/relay.c src/dns.c src/divert.c src/netinfo.c
    src/engine.c third_party/wepoll/wepoll.c)
target_include_directories(core PUBLIC src third_party/wepoll third_party/windivert)
target_compile_definitions(core PUBLIC _WIN32_WINNT=0x0A00 UNICODE _UNICODE)
target_compile_options(core PRIVATE -Wall -Wextra -O2 -fstack-protector-strong)
set_source_files_properties(third_party/wepoll/wepoll.c PROPERTIES COMPILE_OPTIONS "-w")
target_link_libraries(core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/windivert/WinDivert.lib
    ws2_32 mswsock iphlpapi bcrypt advapi32)
target_link_options(core PUBLIC -static)

configure_file(src/engine.rc.in engine.rc @ONLY)
add_executable(goodbyedpi-engine src/main.c ${CMAKE_CURRENT_BINARY_DIR}/engine.rc)
target_compile_options(goodbyedpi-engine PRIVATE $<$<COMPILE_LANGUAGE:C>:-Wall;-Wextra;-O2>)
target_compile_definitions(goodbyedpi-engine PRIVATE ENGINE_VERSION="${ENGINE_VERSION}")
target_link_options(goodbyedpi-engine PRIVATE -s -municode)
target_link_libraries(goodbyedpi-engine PRIVATE core)
file(COPY third_party/windivert/WinDivert.dll third_party/windivert/WinDivert64.sys
    DESTINATION ${CMAKE_CURRENT_BINARY_DIR})

enable_testing()
foreach(t desync fake guard quic shape socks5 tls dnsfb dns divert)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${t}.c)
        add_executable(test_${t} tests/test_${t}.c)
        target_compile_options(test_${t} PRIVATE -UNDEBUG)
        target_link_libraries(test_${t} PRIVATE core)
        add_test(NAME ${t} COMMAND test_${t})
    endif()
endforeach()
