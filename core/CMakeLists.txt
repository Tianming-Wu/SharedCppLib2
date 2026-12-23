# The loop: application, object, signal, timer, thread.
add_library(core STATIC
    src/app.cpp
    src/event_loop.cpp
    src/base.cpp
    src/timer.cpp
    src/thread.cpp
)
add_library(scl2event::core ALIAS core)
target_compile_features(core PUBLIC cxx_std_23)

target_link_libraries(core PRIVATE SharedCppLib2::platform)

target_include_directories(core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

install(TARGETS core
    EXPORT scl2eventTargets
    ARCHIVE DESTINATION ${SCL2EVENT_LIBDIR}
    LIBRARY DESTINATION ${SCL2EVENT_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

install(DIRECTORY include/
    DESTINATION ${SCL2EVENT_HEADERDIR}
    FILES_MATCHING PATTERN "*.hpp" PATTERN "*.h"
)
