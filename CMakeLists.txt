cmake_minimum_required(VERSION 3.24)
project(obs-plexus-blur VERSION 1.1.1 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreadedDLL")

set(OBS_DEPS_DIR "${CMAKE_SOURCE_DIR}/.deps/obs" CACHE PATH "OBS 33 headers and import libs")
set(RUST_STATIC_LIB "${CMAKE_SOURCE_DIR}/target/x86_64-pc-windows-msvc/release/obs_blur_ffi.lib" CACHE FILEPATH "Rust staticlib")

add_library(obs-plexus-blur MODULE
    src/BlurMask.cpp
    src/BlurFilter.cpp
    src/plugin-main.cpp
)

target_include_directories(obs-plexus-blur PRIVATE
    "${CMAKE_SOURCE_DIR}/include"
    "${CMAKE_SOURCE_DIR}/src"
    "${OBS_DEPS_DIR}/include"
)

if(MSVC)
    target_compile_options(obs-plexus-blur PRIVATE /W3 /permissive- /utf-8 /EHsc)
    target_link_options(obs-plexus-blur PRIVATE
        /NODEFAULTLIB:LIBCMT
        /NODEFAULTLIB:LIBCMTD
    )
endif()

target_link_libraries(obs-plexus-blur PRIVATE
    "${RUST_STATIC_LIB}"
    "${OBS_DEPS_DIR}/lib/obs.lib"
    ws2_32
    userenv
    bcrypt
    ntdll
    advapi32
    gdi32
    shell32
    synchronization
)

set_target_properties(obs-plexus-blur PROPERTIES
    OUTPUT_NAME "obs-plexus-blur"
    PREFIX ""
)
