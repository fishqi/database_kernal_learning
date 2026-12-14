cmake_minimum_required(VERSION 3.16)
project(compact LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(compact_page Page.cpp SlotPage.cpp)
target_include_directories(compact_page PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")

include(CTest)
if(BUILD_TESTING)
    find_package(GTest CONFIG REQUIRED)
    add_executable(compact_tests main.cpp)
    target_link_libraries(compact_tests PRIVATE compact_page GTest::gtest_main)
    include(GoogleTest)
    gtest_discover_tests(compact_tests)
endif()
