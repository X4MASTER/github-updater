cmake_minimum_required(VERSION 3.21)
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

project(GitHubUpdater VERSION 1.9.0)

add_library(${PROJECT_NAME} SHARED src/main.cpp src/ModList.cpp src/LogButton.cpp src/DownloadPopup.cpp)

if (NOT DEFINED ENV{GEODE_SDK})
    message(FATAL_ERROR "GEODE_SDK is not set")
endif()

add_subdirectory($ENV{GEODE_SDK} ${CMAKE_CURRENT_BINARY_DIR}/geode)
target_compile_definitions(${PROJECT_NAME} PRIVATE SELF_REPO="$ENV{GITHUB_REPOSITORY}")
setup_geode_mod(${PROJECT_NAME})
