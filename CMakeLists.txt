cmake_minimum_required(VERSION 3.22)
project(remindr VERSION 1.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

set(QT_MIN 6.6.0)
set(KF_MIN 6.0.0)

find_package(ECM ${KF_MIN} REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})
include(KDEInstallDirs)
include(KDECMakeSettings)
include(ECMInstallIcons)

find_package(Qt6 ${QT_MIN} REQUIRED COMPONENTS Core Gui Widgets DBus Test)
find_package(KF6 ${KF_MIN} REQUIRED COMPONENTS Archive WindowSystem StatusNotifierItem GlobalAccel)

add_definitions(-DQT_NO_KEYWORDS -DQT_NO_CAST_FROM_ASCII -DQT_NO_URL_CAST_FROM_STRING)

# Core logic: no GUI, unit tested.
add_library(remindr_core STATIC
    src/core/taskstore.cpp
    src/core/exporter.cpp
)
target_include_directories(remindr_core PUBLIC src/core)
target_link_libraries(remindr_core PUBLIC Qt6::Core KF6::Archive)

add_library(remindr_app STATIC
    src/app.cpp
    src/settings.cpp
    src/mainwindow.cpp
    src/taskrow.cpp
    src/folderheader.cpp
    src/colormenu.cpp
    src/settingsdialog.cpp
    src/kwinbridge.cpp
    src/x11above.cpp
    src/globalshortcut.cpp
    src/autostart.cpp
    src/portal.cpp
    src/appinfo.cpp
    src/theme.cpp
)
target_include_directories(remindr_app PUBLIC src)
target_link_libraries(remindr_app PUBLIC
    remindr_core
    Qt6::Widgets Qt6::DBus
    KF6::WindowSystem KF6::StatusNotifierItem KF6::GlobalAccel
)

add_executable(remindr src/main.cpp resources/resources.qrc)
target_compile_definitions(remindr PRIVATE REMINDR_VERSION="${PROJECT_VERSION}")
target_link_libraries(remindr PRIVATE remindr_app)

install(TARGETS remindr ${KDE_INSTALL_TARGETS_DEFAULT_ARGS})
install(FILES data/local.remindr.tasks.desktop DESTINATION ${KDE_INSTALL_APPDIR})
install(FILES data/local.remindr.tasks.metainfo.xml DESTINATION ${KDE_INSTALL_METAINFODIR})
install(FILES resources/local.remindr.tasks.svg DESTINATION ${KDE_INSTALL_ICONDIR}/hicolor/scalable/apps)

include(CTest)
if(BUILD_TESTING)
    add_executable(test_core tests/test_core.cpp)
    target_link_libraries(test_core PRIVATE remindr_core Qt6::Test KF6::Archive)
    add_test(NAME test_core COMMAND test_core)
    set_tests_properties(test_core PROPERTIES ENVIRONMENT "TZ=UTC;LC_ALL=C;LANG=C")

    # UI test: real widgets, offscreen, on a private D-Bus session so it never touches the desktop.
    add_executable(test_ui tests/test_ui.cpp resources/resources.qrc)
    target_link_libraries(test_ui PRIVATE remindr_app Qt6::Test)
    find_program(DBUS_RUN_SESSION dbus-run-session)
    if(DBUS_RUN_SESSION)
        add_test(NAME test_ui COMMAND ${DBUS_RUN_SESSION} --config-file=${CMAKE_CURRENT_SOURCE_DIR}/tests/dbus-test-session.conf -- $<TARGET_FILE:test_ui>)
        set_tests_properties(test_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;LC_ALL=C;LANG=C")
    endif()
endif()
