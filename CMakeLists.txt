cmake_minimum_required(VERSION 3.20)

project(
    SCL2EventSubsystem
    LANGUAGES CXX
    VERSION 0.1.0
    DESCRIPTION "An event subsystem for SCL2, added useful functionality for building event-driven applications."
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# This project assumes that you have installed scl2 on your computer.
# If you want the fetch to be automatic, see https://github.com/Tianming-Wu/SharedCppLib2/tree/main/doc/cmake/autofetch.md
find_package(SharedCppLib2 REQUIRED)

