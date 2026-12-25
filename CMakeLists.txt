cmake_minimum_required(VERSION 3.24)
project(search_engine VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include(FetchContent)
find_package(Threads REQUIRED)

# Some standalone MinGW distributions ship CMake without a CA bundle.
if(WIN32 AND NOT DEFINED CMAKE_TLS_CAINFO AND NOT DEFINED ENV{CMAKE_TLS_CAINFO})
    find_file(git_ca_bundle ca-bundle.crt
        PATHS "$ENV{ProgramFiles}/Git/usr/ssl/certs" "$ENV{ProgramFiles}/Git/ucrt64/etc/ssl/certs"
        NO_DEFAULT_PATH NO_CACHE)
    if(git_ca_bundle)
        set(CMAKE_TLS_CAINFO "${git_ca_bundle}")
    endif()
endif()

FetchContent_Declare(nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.12.0/json.tar.xz
    URL_HASH SHA256=42f6e95cad6ec532fd372391373363b62a14af6d771056dbfc86160e6dfff7aa
)

set(gtest_disable_pthreads on)
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
set(BUILD_GMOCK OFF CACHE BOOL "Build GoogleMock")
set(INSTALL_GTEST OFF CACHE BOOL "Install GoogleTest")
FetchContent_Declare(googletest
    URL https://github.com/google/googletest/archive/refs/tags/v1.18.0.tar.gz
    URL_HASH SHA256=6e3191c1455468b3fc35a417fb565c1c5071aee1b7e7f85e30cf48a98d37d8b5
)
FetchContent_MakeAvailable(nlohmann_json googletest)

add_library(search_engine_lib STATIC
    src/ConverterJSON.cpp
    src/InvertedIndex.cpp
    src/SearchServer.cpp
)
target_include_directories(search_engine_lib PUBLIC include)
target_link_libraries(search_engine_lib PRIVATE nlohmann_json::nlohmann_json Threads::Threads)

add_executable(search_engine src/main.cpp)
target_link_libraries(search_engine PRIVATE search_engine_lib)

enable_testing()
include(GoogleTest)
add_executable(search_engine_tests tests/tests.cpp)
target_link_libraries(search_engine_tests PRIVATE
    search_engine_lib GTest::gtest_main nlohmann_json::nlohmann_json
)
# MSVC GoogleTest cannot open CMake's discovery JSON in non-ASCII build paths.
if(MSVC AND CMAKE_CURRENT_BINARY_DIR MATCHES "[^ -~]")
    gtest_add_tests(TARGET search_engine_tests)
else()
    gtest_discover_tests(search_engine_tests)
endif()

if(MINGW)
    target_link_options(search_engine PRIVATE -static)
    target_link_options(search_engine_tests PRIVATE -static)
endif()

foreach(target IN ITEMS search_engine_lib search_engine search_engine_tests)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic -Wconversion -Wshadow)
    endif()
endforeach()

# Keep the executable beside the input files, including on multi-config generators.
foreach(config IN LISTS CMAKE_CONFIGURATION_TYPES)
    string(TOUPPER "${config}" config_upper)
    set_target_properties(search_engine PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${CMAKE_CURRENT_BINARY_DIR}")
endforeach()
file(GLOB_RECURSE resources CONFIGURE_DEPENDS RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" "resources/*")
foreach(input IN ITEMS config.json requests.json ${resources})
    configure_file("${input}" "${input}" COPYONLY)
endforeach()
