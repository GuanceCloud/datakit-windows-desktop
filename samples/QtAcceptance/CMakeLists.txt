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
    main.cpp
    acceptance.qrc)

target_compile_features(guance_qt_acceptance PRIVATE cxx_std_17)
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
