cmake_minimum_required(VERSION 3.20)

project(GuanceWindowsQtSamples LANGUAGES CXX)

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core Widgets Network)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core Widgets Network)
find_package(GuanceWindowsNative CONFIG REQUIRED)

add_executable(guance_qt_standalone standalone.cpp)
target_compile_features(guance_qt_standalone PRIVATE cxx_std_17)
target_link_libraries(guance_qt_standalone PRIVATE
    Guance::WindowsQtWidgets
    Guance::WindowsQtNetwork)

add_executable(guance_qt_mixed mixed.cpp)
target_compile_features(guance_qt_mixed PRIVATE cxx_std_17)
target_link_libraries(guance_qt_mixed PRIVATE
    Guance::WindowsNative
    Guance::WindowsQtWidgets)
