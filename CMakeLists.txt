cmake_minimum_required(VERSION 3.16)
project(realtime-adas-pipeline LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

set(CMAKE_CXX_FLAGS_DEBUG   "-g -O0")
set(CMAKE_CXX_FLAGS_RELEASE "-O2")

find_package(Threads REQUIRED)

include_directories(include)

set(CORE_SOURCES
    src/LatencyMonitor.cpp
    src/ThreadWorker.cpp
    src/Pipeline.cpp
)

add_library(adas_core STATIC ${CORE_SOURCES})
target_link_libraries(adas_core Threads::Threads)

add_executable(adas_pipeline src/main.cpp)
target_link_libraries(adas_pipeline adas_core)

enable_testing()
add_executable(test_deadline tests/test_deadline.cpp)
target_link_libraries(test_deadline adas_core)
add_test(NAME deadline_violations COMMAND test_deadline)
