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

# Multi-config builds: give each configuration its own library name so Debug and
# Release can coexist in one install prefix. This is the convention used by the
# other projects in the ecosystem.
set(CMAKE_DEBUG_POSTFIX "d")
set(CMAKE_RELEASE_POSTFIX "")
set(CMAKE_RELWITHDEBINFO_POSTFIX "rd")
set(CMAKE_MINSIZEREL_POSTFIX "s")

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

# MSVC reads the sources in the system code page unless told otherwise.
if(MSVC)
    add_compile_options(/utf-8)
endif()

# This project assumes that you have installed scl2 on your computer.
# If you want the fetch to be automatic, see https://github.com/Tianming-Wu/SharedCppLib2/tree/main/doc/cmake/autofetch.md
find_package(SharedCppLib2 REQUIRED)

# ── the library ───────────────────────────────────────────────────────────
add_library(scl2event STATIC src/app.cpp src/base.cpp)
add_library(SCL2EventSubsystem::scl2event ALIAS scl2event)

target_link_libraries(scl2event PRIVATE SharedCppLib2::platform)

target_include_directories(scl2event PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

# ── install / find_package support ────────────────────────────────────────
# The headers are installed inside the SharedCppLib2 header tree, so a consumer
# includes them as <SharedCppLib2/event/app.hpp>.
set(SCL2EVENT_HEADERDIR "${CMAKE_INSTALL_INCLUDEDIR}/SharedCppLib2/event")
set(SCL2EVENT_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/SCL2EventSubsystem")

install(TARGETS scl2event
    EXPORT SCL2EventSubsystemTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY include/
    DESTINATION ${SCL2EVENT_HEADERDIR}
    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h"
)

install(EXPORT SCL2EventSubsystemTargets
    FILE SCL2EventSubsystemTargets.cmake
    NAMESPACE SCL2EventSubsystem::
    DESTINATION ${SCL2EVENT_CMAKEDIR}
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SCL2EventSubsystemConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/SCL2EventSubsystemConfig.cmake"
    INSTALL_DESTINATION ${SCL2EVENT_CMAKEDIR}
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/SCL2EventSubsystemConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/SCL2EventSubsystemConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/SCL2EventSubsystemConfigVersion.cmake"
    DESTINATION ${SCL2EVENT_CMAKEDIR}
)

