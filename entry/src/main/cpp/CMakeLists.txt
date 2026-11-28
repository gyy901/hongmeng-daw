# 多轨录音DAW native引擎
cmake_minimum_required(VERSION 3.5.0)
project(daw_engine)

set(NATIVERENDER_ROOT_PATH ${CMAKE_CURRENT_SOURCE_DIR})

include_directories(
    ${NATIVERENDER_ROOT_PATH}
    ${NATIVERENDER_ROOT_PATH}/engine
)

add_library(daw_engine SHARED
    napi_init.cpp
    engine/daw_engine.cpp
    engine/track.cpp
    engine/effects.cpp
)

set_target_properties(daw_engine PROPERTIES
    CXX_STANDARD 17
    CXX_STANDARD_REQUIRED ON
)

find_library(hilog-lib hilog_ndk.z)
find_library(audio-lib ohaudio)

target_link_libraries(daw_engine PUBLIC
    libace_napi.z.so
    libohaudio.so
    libhilog_ndk.z.so
)
