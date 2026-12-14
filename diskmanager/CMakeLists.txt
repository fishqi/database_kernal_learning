cmake_minimum_required(VERSION 3.16)
project(diskmanager LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(diskmanager Page.cpp SlotPage.cpp File.cpp DiskManager.cpp)
target_include_directories(diskmanager PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

include(CTest)
if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)
    add_executable(diskmanager_tests main.cpp DiskManagerTest.cpp)
    target_link_libraries(diskmanager_tests PRIVATE diskmanager GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(diskmanager_tests)
endif()
