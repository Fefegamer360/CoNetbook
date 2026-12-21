cmake_minimum_required(VERSION 3.16)
project(CoNetbook LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    add_definitions(-D_WIN32_WINNT=0x0601)
endif()

add_library(conetbook_core STATIC
    networking/UdpSocket.cpp
)
target_include_directories(conetbook_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(CoNetbookHost host/main.cpp)
target_link_libraries(CoNetbookHost PRIVATE conetbook_core)

add_executable(CoNetbookClient client/main.cpp)
target_link_libraries(CoNetbookClient PRIVATE conetbook_core)

if(WIN32)
    target_link_libraries(CoNetbookHost PRIVATE ws2_32 winmm gdi32 user32)
    target_link_libraries(CoNetbookClient PRIVATE ws2_32 winmm opengl32 gdi32 user32)
    if(MINGW)
        target_link_options(CoNetbookHost PRIVATE -static -static-libgcc -static-libstdc++)
        target_link_options(CoNetbookClient PRIVATE -static -static-libgcc -static-libstdc++)
    endif()
else()
    target_link_libraries(CoNetbookHost PRIVATE pthread)
    target_link_libraries(CoNetbookClient PRIVATE pthread)
endif()

enable_testing()
add_executable(conetbook_tests tests/test_all.cpp)
target_link_libraries(conetbook_tests PRIVATE conetbook_core)
add_test(NAME conetbook_unit_tests COMMAND conetbook_tests)
