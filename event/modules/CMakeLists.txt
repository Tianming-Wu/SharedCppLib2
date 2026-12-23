# These adapters reuse ordinary SCL2 targets. No compile mode leaks to consumers.
function(scl2event_adapter name source)
    set(target scl2event_${name})
    add_library(${target} STATIC ${source}.cpp)
    add_library(scl2event::${name} ALIAS ${target})
    set_target_properties(${target} PROPERTIES EXPORT_NAME ${name})
    target_link_libraries(${target} PUBLIC scl2event::core ${name})
    target_include_directories(${target} PUBLIC
        "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
        "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
    install(TARGETS ${target} EXPORT scl2eventTargets ARCHIVE DESTINATION ${SCL2EVENT_LIBDIR})
    install(FILES ${source}.hpp DESTINATION ${SCL2EVENT_HEADERDIR})
endfunction()

scl2event_adapter(i18n language)
if(WIN32)
    scl2event_adapter(pipe pipe_reader)
endif()
