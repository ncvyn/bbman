cmake_minimum_required(VERSION 3.20)
project(bbman CXX)
set(CMAKE_CXX_STANDARD 26)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

find_package(OpenSSL REQUIRED)

set(HTTPLIB_USE_BROTLI_IF_AVAILABLE OFF CACHE BOOL "" FORCE)
set(HTTPLIB_USE_ZSTD_IF_AVAILABLE OFF CACHE BOOL "" FORCE)

set(LEXBOR_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(LEXBOR_BUILD_TESTS OFF CACHE BOOL "" FORCE)

FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib
    GIT_TAG        master
)
FetchContent_MakeAvailable(httplib)

FetchContent_Declare(tinyxml2
    GIT_REPOSITORY https://github.com/leethomason/tinyxml2
    GIT_TAG        master
)
FetchContent_MakeAvailable(tinyxml2)

FetchContent_Declare(
    lexbor
    GIT_REPOSITORY https://github.com/lexbor/lexbor.git
    GIT_TAG        v2.5.0
)
FetchContent_MakeAvailable(lexbor)

add_executable(bbman src/main.cpp src/eoutln.cpp src/feed.cpp)

target_compile_definitions(bbman PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)

target_link_libraries(bbman PRIVATE
    httplib::httplib
    OpenSSL::SSL
    tinyxml2::tinyxml2
    lexbor_static
)

enable_testing()

add_executable(bbman_tests tests/test_feed.cpp src/feed.cpp)
target_include_directories(bbman_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(bbman_tests PRIVATE
    tinyxml2::tinyxml2
    lexbor_static
)

add_test(NAME feed COMMAND bbman_tests)
