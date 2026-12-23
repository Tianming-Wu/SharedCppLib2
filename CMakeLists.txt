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

# ── layout ────────────────────────────────────────────────────────────────
# core/  the loop itself: application, object, signal, timer, thread
# utils/ built on the loop but not the loop: watchers and the like
# ui/    the bridge to the GUI library
#
# A module owns its target and its install rules. The headers go inside the
# SharedCppLib2 header tree, so a consumer includes them as
# <SharedCppLib2/event/app.hpp>.
set(SCL2EVENT_HEADERDIR "${CMAKE_INSTALL_INCLUDEDIR}/SharedCppLib2/event")
set(SCL2EVENT_CMAKEDIR "${CMAKE_INSTALL_LIBDIR}/cmake/scl2event")

# The libraries sit in their own directory, beside lib/scl2 and lib/scl2ext.
set(SCL2EVENT_LIBDIR "${CMAKE_INSTALL_LIBDIR}/scl2event")

add_subdirectory(core)
add_subdirectory(utils)
add_subdirectory(ui)

# The umbrella header, which pulls in what a program usually wants.
install(FILES include/evs.hpp DESTINATION ${SCL2EVENT_HEADERDIR})

install(EXPORT scl2eventTargets
    FILE scl2eventTargets.cmake
    NAMESPACE scl2event::
    DESTINATION ${SCL2EVENT_CMAKEDIR}
)

configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/scl2eventConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/scl2eventConfig.cmake"
    INSTALL_DESTINATION ${SCL2EVENT_CMAKEDIR}
)

write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/scl2eventConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/scl2eventConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/scl2eventConfigVersion.cmake"
    DESTINATION ${SCL2EVENT_CMAKEDIR}
)


option(SCL2EVENT_BUILD_TESTS "Build event subsystem tests" OFF)
if(SCL2EVENT_BUILD_TESTS)
    enable_testing()
    add_executable(event_tests tests/events.cpp)
    target_link_libraries(event_tests PRIVATE scl2event::utils)
    add_test(NAME events COMMAND event_tests)
    set_tests_properties(events PROPERTIES TIMEOUT 15)
endif()
