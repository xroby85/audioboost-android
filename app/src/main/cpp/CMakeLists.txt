cmake_minimum_required(VERSION 3.22.1)
project("audioboost" LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

# Oboe
include(FetchContent)
FetchContent_Declare(
    oboe
    GIT_REPOSITORY https://github.com/google/oboe.git
    GIT_TAG        1.8.0
)
FetchContent_MakeAvailable(oboe)

# JNI include
include_directories(${ANDROID_SYSROOT}/usr/include)

# Our includes
include_directories(include)

add_library(
    audioboost SHARED
    src/AudioEngine.cpp
    src/JniBridge.cpp
)

target_link_libraries(
    audioboost
    oboe::oboe
    android
    log
)
