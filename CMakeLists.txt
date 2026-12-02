cmake_minimum_required(VERSION 3.16)
project(konaste-updater C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

find_package(OpenSSL REQUIRED)
find_package(Threads REQUIRED)

# Prefer the normal CMake package, but fall back to the versioned shared
# library plus the bundled compat headers when curl development files are
# not installed (a common situation with libcurl.so.4 only).
find_package(CURL QUIET)
if(NOT CURL_FOUND)
    find_library(CURL_FALLBACK_LIBRARY NAMES curl libcurl.so.4 libcurl.4 dylib)
    if(NOT CURL_FALLBACK_LIBRARY)
        message(FATAL_ERROR "No se encontró libcurl")
    endif()
endif()

file(GLOB SOURCES src/*.c)
add_executable(konaste-updater ${SOURCES})
target_include_directories(konaste-updater PRIVATE include compat)
target_compile_options(konaste-updater PRIVATE -Wall -Wextra)
target_compile_definitions(konaste-updater PRIVATE _GNU_SOURCE)
if(CURL_FOUND)
    target_link_libraries(konaste-updater PRIVATE
        CURL::libcurl OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
else()
    target_link_libraries(konaste-updater PRIVATE
        ${CURL_FALLBACK_LIBRARY} OpenSSL::SSL OpenSSL::Crypto Threads::Threads)
endif()

install(TARGETS konaste-updater RUNTIME DESTINATION bin)
