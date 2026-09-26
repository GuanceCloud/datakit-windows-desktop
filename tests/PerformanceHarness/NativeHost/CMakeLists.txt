cmake_minimum_required(VERSION 3.20)

project(GuanceWindowsPerformanceNativeHost LANGUAGES CXX)

add_executable(guance_windows_performance_native_host WIN32
    native_performance_host.cpp)

target_compile_features(guance_windows_performance_native_host PRIVATE cxx_std_17)
target_compile_definitions(guance_windows_performance_native_host PRIVATE
    GUANCE_WINDOWS_NATIVE_STATIC=1
    NOMINMAX=1
    UNICODE=1
    _UNICODE=1
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00)
target_include_directories(guance_windows_performance_native_host PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../../src/Guance.Windows.Native/include")
target_link_libraries(guance_windows_performance_native_host PRIVATE
    psapi
    shell32
    winhttp)

if(MSVC)
    target_compile_options(guance_windows_performance_native_host PRIVATE
        /EHsc
        /W4
        /permissive-)
endif()
