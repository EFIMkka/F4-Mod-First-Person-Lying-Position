cmake_minimum_required(VERSION 4.2)

project(FirstPersonLyingPosition VERSION 0.3.3 LANGUAGES CXX)

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/src/Version.h.in"
    "${CMAKE_CURRENT_BINARY_DIR}/generated/Version.h"
    @ONLY
)

if (NOT TARGET CommonLibF4::CommonLibF4)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/external/CommonLibF4RD/CommonLibF4"
        CommonLibF4
    )
endif ()

find_package(spdlog REQUIRED CONFIG)
find_package(nlohmann_json CONFIG REQUIRED)

add_library(
    ${PROJECT_NAME}
    SHARED
    src/McmKeybindDefaults.cpp
    src/McmKeybindDefaults.h
    src/LyingPosition.cpp
    src/LyingPosition.h
    src/main.cpp
    src/Plugin.cpp
    src/Plugin.h
    src/PCH.h
)

target_compile_features(${PROJECT_NAME} PRIVATE cxx_std_20)
target_compile_definitions(${PROJECT_NAME} PRIVATE _UNICODE)
target_include_directories(
    ${PROJECT_NAME}
    PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/src"
        "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)
target_link_libraries(
    ${PROJECT_NAME}
    PRIVATE
        CommonLibF4::CommonLibF4
        nlohmann_json::nlohmann_json
        spdlog::spdlog
)

if (MSVC)
    target_compile_options(${PROJECT_NAME} PRIVATE /W4 /WX /external:W0 /utf-8 /permissive-)
endif ()

set_target_properties(${PROJECT_NAME} PROPERTIES OUTPUT_NAME "FirstPersonLyingPosition")
