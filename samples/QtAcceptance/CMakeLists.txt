cmake_minimum_required(VERSION 3.20)

project(GuanceWindowsQtAcceptance LANGUAGES CXX)

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS
    Core Gui Widgets Network Qml Quick WebChannel WebEngineWidgets)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS
    Core Gui Widgets Network Qml Quick WebChannel WebEngineWidgets)
find_package(GuanceWindowsNative CONFIG REQUIRED)

add_executable(guance_qt_acceptance
    control_catalog_page.cpp
    main.cpp
    acceptance.qrc)

add_custom_target(qt_acceptance_photo
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:guance_qt_acceptance>/assets"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/assets/rocket.jpg"
        "$<TARGET_FILE_DIR:guance_qt_acceptance>/assets/rocket.jpg"
    VERBATIM)
add_dependencies(guance_qt_acceptance qt_acceptance_photo)

target_compile_features(guance_qt_acceptance PRIVATE cxx_std_17)
target_compile_options(guance_qt_acceptance PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
set(catalog_dir "${CMAKE_CURRENT_SOURCE_DIR}/../../src/Guance.Windows.Qt/tests")
target_include_directories(guance_qt_acceptance PRIVATE "${catalog_dir}")
include("${catalog_dir}/control_catalog.cmake")
guance_enable_control_catalog(guance_qt_acceptance)
target_link_libraries(guance_qt_acceptance PRIVATE
    Guance::WindowsNative
    Guance::WindowsQtWidgets
    Guance::WindowsQtQml
    Guance::WindowsQtNetwork
    Guance::WindowsQtWebEngine
    Qt${QT_VERSION_MAJOR}::Gui
    Qt${QT_VERSION_MAJOR}::Widgets
    Qt${QT_VERSION_MAJOR}::Network
    Qt${QT_VERSION_MAJOR}::Qml
    Qt${QT_VERSION_MAJOR}::Quick
    Qt${QT_VERSION_MAJOR}::WebChannel
    Qt${QT_VERSION_MAJOR}::WebEngineWidgets)

set(QT_ACCEPTANCE_DATAWAY_CONFIG "" CACHE FILEPATH "Local sample JSON to use for DataWay when launching the acceptance app")
set(launch_command "\"%~dp0guance_qt_acceptance.exe\" %*")
if(QT_ACCEPTANCE_DATAWAY_CONFIG)
    set(launch_command "\"${CMAKE_COMMAND}\" -P \"${CMAKE_CURRENT_SOURCE_DIR}/start-dataway.cmake\" \"${QT_ACCEPTANCE_DATAWAY_CONFIG}\" \"%~dp0guance_qt_acceptance.exe\" %*")
endif()
file(GENERATE OUTPUT "$<TARGET_FILE_DIR:guance_qt_acceptance>/start-qt-acceptance.cmd"
    CONTENT "@echo off\r\nsetlocal\r\nset \"PATH=$<TARGET_FILE_DIR:Qt${QT_VERSION_MAJOR}::Core>;$<TARGET_FILE_DIR:Guance::WindowsNative>;%PATH%\"\r\n${launch_command}\r\n")
