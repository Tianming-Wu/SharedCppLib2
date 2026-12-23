# Things built on the loop, but not the loop itself: a directory watcher, a
# schedule, a queue.
add_library(scl2event_utils STATIC
    src/directory_watcher.cpp
)
add_library(scl2event::utils ALIAS scl2event_utils)
set_target_properties(scl2event_utils PROPERTIES EXPORT_NAME utils)

target_link_libraries(scl2event_utils PUBLIC scl2event::core)

target_include_directories(scl2event_utils PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/../include>"
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>"
)

install(TARGETS scl2event_utils
    EXPORT scl2eventTargets
    ARCHIVE DESTINATION ${SCL2EVENT_LIBDIR}
    LIBRARY DESTINATION ${SCL2EVENT_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

# Listed one by one: this directory also holds headers that are not part of the
# package.
install(FILES include/directory_watcher.hpp DESTINATION ${SCL2EVENT_HEADERDIR})
