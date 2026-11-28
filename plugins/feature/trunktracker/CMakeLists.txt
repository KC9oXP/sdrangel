project(trunktracker)

set(trunktracker_SOURCES
    trunktracker.cpp
    trunktrackercontroller.cpp
    trunktrackerplaylist.cpp
    trunktrackersettings.cpp
    trunktrackerplugin.cpp
)

set(trunktracker_HEADERS
    trunktracker.h
    trunktrackercontroller.h
    trunktrackerplaylist.h
    trunktrackersettings.h
    trunktrackerplugin.h
)

include_directories(
    ${CMAKE_SOURCE_DIR}/swagger/sdrangel/code/qt5/client
)

if(NOT SERVER_MODE)
    set(trunktracker_SOURCES
        ${trunktracker_SOURCES}
        trunktrackergui.cpp
    )
    set(trunktracker_HEADERS
        ${trunktracker_HEADERS}
        trunktrackergui.h
    )

    set(TARGET_NAME ${PLUGINS_PREFIX}featuretrunktracker)
    set(TARGET_LIB "Qt::Widgets")
    set(TARGET_LIB_GUI "sdrgui")
    set(INSTALL_FOLDER ${INSTALL_PLUGINS_DIR})
else()
    set(TARGET_NAME ${PLUGINSSRV_PREFIX}featuretrunktrackersrv)
    set(TARGET_LIB "")
    set(TARGET_LIB_GUI "")
    set(INSTALL_FOLDER ${INSTALL_PLUGINSSRV_DIR})
endif()

if(NOT Qt6_FOUND)
    add_library(${TARGET_NAME} ${trunktracker_SOURCES})
else()
    qt_add_plugin(${TARGET_NAME} CLASS_NAME TrunkTrackerPlugin)
    target_sources(${TARGET_NAME} PRIVATE ${trunktracker_SOURCES})
endif()

if(NOT BUILD_SHARED_LIBS)
    set_property(GLOBAL APPEND PROPERTY STATIC_PLUGINS_PROPERTY ${TARGET_NAME})
endif()

target_link_libraries(${TARGET_NAME} PRIVATE
    Qt::Core
    ${TARGET_LIB}
    sdrbase
    ${TARGET_LIB_GUI}
)

install(TARGETS ${TARGET_NAME} DESTINATION ${INSTALL_FOLDER})

if (WIN32)
    install(FILES $<TARGET_PDB_FILE:${TARGET_NAME}> CONFIGURATIONS Debug RelWithDebInfo DESTINATION ${INSTALL_FOLDER})
endif()
