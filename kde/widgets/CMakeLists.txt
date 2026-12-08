find_package(Python3 REQUIRED COMPONENTS Interpreter)
set(CMAKE_AUTOMOC ON)

set(shader_output "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(GLOB widget_shaders CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/common/shaders/*.frag")
file(GLOB widget_includes CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/common/shaders/*.glsl"
    "${CMAKE_CURRENT_SOURCE_DIR}/../effect/shaders/*.glsl")
foreach(shader IN LISTS widget_shaders)
    get_filename_component(name "${shader}" NAME)
    list(APPEND shader_binaries "${shader_output}/${name}.qsb")
endforeach()
add_custom_command(OUTPUT ${shader_binaries}
    COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/build_widget_shaders.py"
        "$<TARGET_FILE:Qt6::qsb>" "${shader_output}"
    DEPENDS ${widget_shaders} ${widget_includes} build_widget_shaders.py wallpaper-material.glsl Qt6::qsb
    VERBATIM)

set(qml_output "${CMAKE_CURRENT_BINARY_DIR}/qml/org/mineralgl")
set(qml_sources common/LiquidGlass.qml common/TextGlass.qml common/MaterialEffect.qml
    common/WidgetColors.qml common/GlassAppearancePage.qml)
foreach(qml IN LISTS qml_sources)
    get_filename_component(name "${qml}" NAME)
    set_source_files_properties("${qml}" PROPERTIES QT_RESOURCE_ALIAS "${name}")
endforeach()

qt_add_qml_module(mineralglwidgets
    URI org.mineralgl
    VERSION 1.0
    RESOURCE_PREFIX /qt/qml
    PLUGIN_TARGET mineralglwidgets
    OUTPUT_DIRECTORY "${qml_output}"
    SOURCES ../shared/wallpapersettings.h ../shared/wallpapersettings.cpp
    QML_FILES ${qml_sources})
set_target_properties(mineralglwidgets PROPERTIES PREFIX "${CMAKE_SHARED_LIBRARY_PREFIX}")
qt_add_resources(mineralglwidgets widgetshaders PREFIX /qt/qml/org/mineralgl/shaders
    BASE "${shader_output}" FILES ${shader_binaries})
target_include_directories(mineralglwidgets PRIVATE ../effect ../shared "${PROJECT_BINARY_DIR}/effect")
target_link_libraries(mineralglwidgets PRIVATE Qt6::Gui Qt6::Qml Qt6::Quick Qt6::DBus KF6::ConfigCore)
install(TARGETS mineralglwidgets LIBRARY DESTINATION "${KDE_INSTALL_QMLDIR}/org/mineralgl")
install(FILES "${qml_output}/qmldir" "${qml_output}/mineralglwidgets.qmltypes"
    DESTINATION "${KDE_INSTALL_QMLDIR}/org/mineralgl")

# Keep applet package IDs so existing Plasma layouts and widget data survive.
install(DIRECTORY applets/ DESTINATION "${KDE_INSTALL_DATADIR}/plasma/plasmoids" COMPONENT Widgets)
install(DIRECTORY local.liquidsystemload org.mineralgl.settings
    DESTINATION "${KDE_INSTALL_DATADIR}/plasma/plasmoids" COMPONENT Widgets)
