# The loop: application, object, signal, timer, thread.
add_library(scl2event_core STATIC
    src/app.cpp
    src/event_loop.cpp
    src/base.cpp
    src/timer.cpp
    src/thread.cpp
)
add_library(scl2event::core ALIAS scl2event_core)
set_target_properties(scl2event_core PROPERTIES EXPORT_NAME core)
target_compile_features(scl2event_core PUBLIC cxx_std_23)

if(SCL2EVENT_INTEGRATED)
    target_link_libraries(scl2event_core PRIVATE platform)
    target_compile_definitions(scl2event_core PRIVATE SCL2EVENT_USE_PLATFORM)
endif()

target_include_directories(scl2event_core PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

install(TARGETS scl2event_core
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
