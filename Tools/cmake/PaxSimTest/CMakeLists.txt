cmake_minimum_required(VERSION 3.16)
project(PaxSimTest LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

add_executable(PaxSimTest
    PaxSimTest.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FPaxGameState.cpp
    ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim/FGalaxyGenerator.cpp
)

target_include_directories(PaxSimTest PRIVATE ${CMAKE_SOURCE_DIR}/../../../Source/PaxSim)

add_test(NAME PaxSimTest COMMAND PaxSimTest)
