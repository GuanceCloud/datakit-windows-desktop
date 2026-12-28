cmake_minimum_required(VERSION 3.20)

project(GuanceWindowsNative VERSION 0.1.0 LANGUAGES C CXX)

set(
    GUANCE_WINDOWS_NATIVE_SDK_VERSION
    "${PROJECT_VERSION}"
    CACHE STRING
    "Version reported by the native SDK")
if(NOT GUANCE_WINDOWS_NATIVE_SDK_VERSION MATCHES
   "^(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)\\.(0|[1-9][0-9]*)(-(alpha|beta)\\.[1-9][0-9]*)?$")
    message(FATAL_ERROR
        "GUANCE_WINDOWS_NATIVE_SDK_VERSION must be a supported release version")
endif()

configure_file(
    src/sdk_version.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/sdk_version.h"
    @ONLY)

# Keep the native and managed RUM protocol exclusions in sync.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/rum_reserved_keys.txt")
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/src/rum_reserved_keys.txt" RUM_RESERVED_KEYS)
list(SORT RUM_RESERVED_KEYS)
list(JOIN RUM_RESERVED_KEYS "\",\n        \"" RUM_RESERVED_KEYS)
configure_file(src/rum_reserved_keys.h.in
    "${CMAKE_CURRENT_BINARY_DIR}/generated/rum_reserved_keys.h" @ONLY)

include(CMakePackageConfigHelpers)
include(CTest)
include(GNUInstallDirs)

option(BUILD_SHARED_LIBS "Build the native SDK as a shared library" ON)
option(GUANCE_WINDOWS_NATIVE_BUILD_DIAGNOSTICS
    "Build the optional local-only SDK diagnostics collector" OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_REPLAY
    "Build the optional native Session Replay component" OFF)
option(
    GUANCE_WINDOWS_NATIVE_BUILD_ELECTRON_BRIDGE
    "Build the optional Electron native bridge executable"
    OFF)
option(
    GUANCE_WINDOWS_NATIVE_STAGE_RUNTIME
    "Write local Windows runtime artifacts for managed/Electron packaging"
    OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_QT_ADAPTER
    "Build the Qt Core, Widgets, QML, and Network adapter modules" OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_QT_CORE "Build the Qt Core adapter" OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS "Build Qt Widgets instrumentation" OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML "Build Qt Quick/QML instrumentation" OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK "Build Qt Network instrumentation" OFF)
option(GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE "Build Qt WebEngine instrumentation" OFF)

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_ADAPTER)
    set(GUANCE_WINDOWS_NATIVE_BUILD_QT_CORE ON)
    set(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS ON)
    set(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML ON)
    set(GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK ON)
endif()
if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS OR
   GUANCE_WINDOWS_NATIVE_BUILD_QT_QML OR
   GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK OR
   GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
    set(GUANCE_WINDOWS_NATIVE_BUILD_QT_CORE ON)
endif()
set(
    GUANCE_WINDOWS_NATIVE_RUNTIME_ARCH
    "x64"
    CACHE STRING
    "Runtime architecture directory used when staging Windows artifacts")
set_property(
    CACHE GUANCE_WINDOWS_NATIVE_RUNTIME_ARCH
    PROPERTY STRINGS x64 x86 arm64)

if(MSVC)
    add_compile_options($<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
endif()

add_library(guance_windows_native
    src/anonymous_user_id.cpp
    src/async_persistence.cpp
    src/application_version.cpp
    src/application_launch_monitor.cpp
    src/application_launch_state.cpp
    src/data_modifier.cpp
    src/deflate.cpp
    src/electron_bridge_protocol.cpp
    src/electron_bridge_server.cpp
    src/sdk.cpp
    src/self_traffic.cpp
    src/line_protocol.cpp
    src/crash_envelope.cpp
    src/hang_state_machine.cpp
    src/native_crash_reporter.cpp
    src/native_monitoring.cpp
    src/queue_store.cpp
    src/replay_bridge.cpp
    src/resource_collection.cpp
    src/trace_context.cpp
    src/rum_core.cpp
    src/thread_stack_sampler.cpp
    src/transport.cpp
    src/ui_hang_monitor.cpp
)
add_library(Guance::WindowsNative ALIAS guance_windows_native)

set_target_properties(guance_windows_native PROPERTIES
    EXPORT_NAME WindowsNative
    OUTPUT_NAME guance_windows_native
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}")

target_compile_features(guance_windows_native PUBLIC cxx_std_17)
target_include_directories(guance_windows_native
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE
        src
        "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(guance_windows_native
    PRIVATE
        $<$<BOOL:${BUILD_SHARED_LIBS}>:GUANCE_WINDOWS_NATIVE_BUILDING_DLL=1>
    PUBLIC
        $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:GUANCE_WINDOWS_NATIVE_STATIC=1>)

if(WIN32)
    target_compile_definitions(guance_windows_native PRIVATE
        GUANCE_WINDOWS_NATIVE_WINDOWS=1
        WINVER=0x0601
        _WIN32_WINNT=0x0601)
    target_link_libraries(guance_windows_native PRIVATE
        dbghelp
        bcrypt
        dwmapi
        winhttp
        version
        ole32
        oleaut32
        uiautomationcore)
endif()

function(guance_enable_assertions target_name)
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /UNDEBUG)
    else()
        target_compile_options(${target_name} PRIVATE -UNDEBUG)
    endif()
endfunction()

set(GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS guance_windows_native)
set(GUANCE_WINDOWS_NATIVE_QT_VERSION_MAJOR 0)

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_CORE)
    add_subdirectory(
        "${CMAKE_CURRENT_SOURCE_DIR}/../Guance.Windows.Qt"
        "${CMAKE_CURRENT_BINARY_DIR}/qt")
endif()

if(WIN32 AND GUANCE_WINDOWS_NATIVE_BUILD_REPLAY)
    add_library(guance_windows_replay SHARED
        src/replay_module.cpp
        src/queue_store.cpp
        src/transport.cpp
        src/deflate.cpp
        src/line_protocol.cpp
        src/resource_collection.cpp
        src/self_traffic.cpp)
    add_library(Guance::Replay ALIAS guance_windows_replay)
    set_target_properties(guance_windows_replay PROPERTIES
        EXPORT_NAME Replay OUTPUT_NAME guance_windows_replay
        VERSION "${PROJECT_VERSION}" SOVERSION "${PROJECT_VERSION_MAJOR}")
    target_compile_features(guance_windows_replay PUBLIC cxx_std_17)
    target_include_directories(guance_windows_replay PRIVATE
        include src "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_definitions(guance_windows_replay PRIVATE
        GUANCE_WINDOWS_REPLAY_COMPONENT=1
        GUANCE_WINDOWS_NATIVE_BUILDING_DLL=1
        GUANCE_WINDOWS_NATIVE_WINDOWS=1
        WINVER=0x0601 _WIN32_WINNT=0x0601)
    target_link_libraries(guance_windows_replay PRIVATE
        bcrypt winhttp version ole32 oleaut32 uiautomationcore)
    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS guance_windows_replay)
    if(BUILD_TESTING)
        add_executable(native_replay_buffer_smoke tests/native_replay_buffer_smoke.cpp)
        target_include_directories(native_replay_buffer_smoke PRIVATE include src)
        target_compile_features(native_replay_buffer_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_replay_buffer_smoke PRIVATE guance_windows_replay)
        guance_enable_assertions(native_replay_buffer_smoke)
        add_test(NAME native_replay_buffer_smoke COMMAND native_replay_buffer_smoke)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_replay_buffer_smoke)

        add_executable(native_replay_window_smoke tests/native_replay_window_smoke.cpp src/queue_store.cpp)
        set_property(SOURCE tests/native_replay_window_smoke.cpp APPEND PROPERTY
            OBJECT_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/src/replay_module.cpp")
        target_include_directories(native_replay_window_smoke PRIVATE include src "${CMAKE_CURRENT_BINARY_DIR}/generated")
        target_compile_features(native_replay_window_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_replay_window_smoke PRIVATE user32)
        add_test(NAME native_replay_window_smoke COMMAND native_replay_window_smoke)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_replay_window_smoke)

        add_executable(native_replay_optional_smoke tests/native_replay_optional_smoke.cpp)
        target_include_directories(native_replay_optional_smoke PRIVATE include)
        target_compile_features(native_replay_optional_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_replay_optional_smoke PRIVATE guance_windows_native)
        add_dependencies(native_replay_optional_smoke guance_windows_replay)
        guance_enable_assertions(native_replay_optional_smoke)
        add_test(NAME native_replay_optional_smoke COMMAND native_replay_optional_smoke)
        set_tests_properties(native_replay_optional_smoke PROPERTIES TIMEOUT 30)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_replay_optional_smoke)
    endif()
endif()
if(GUANCE_WINDOWS_NATIVE_BUILD_DIAGNOSTICS)
    add_library(guance_windows_diagnostics src/diagnostics_collector.cpp)
    add_library(Guance::Diagnostics ALIAS guance_windows_diagnostics)
    set_target_properties(guance_windows_diagnostics PROPERTIES
        EXPORT_NAME Diagnostics OUTPUT_NAME guance_windows_diagnostics)
    target_compile_features(guance_windows_diagnostics PUBLIC cxx_std_17)
    target_include_directories(guance_windows_diagnostics PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
        PRIVATE src)
    target_compile_definitions(guance_windows_diagnostics
        PRIVATE $<$<BOOL:${BUILD_SHARED_LIBS}>:GUANCE_DIAGNOSTICS_BUILDING_DLL=1>
        PUBLIC $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:GUANCE_DIAGNOSTICS_STATIC=1>)
    target_link_libraries(guance_windows_diagnostics PRIVATE guance_windows_native)
    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS guance_windows_diagnostics)
    if(BUILD_TESTING)
        add_executable(native_diagnostics_state_smoke
            tests/native_diagnostics_state_smoke.cpp src/self_traffic.cpp src/diagnostics_collector.cpp)
        target_include_directories(native_diagnostics_state_smoke PRIVATE include src)
        target_compile_features(native_diagnostics_state_smoke PRIVATE cxx_std_17)
        target_compile_definitions(native_diagnostics_state_smoke PRIVATE GUANCE_WINDOWS_NATIVE_STATIC=1 GUANCE_DIAGNOSTICS_STATIC=1)
        guance_enable_assertions(native_diagnostics_state_smoke)
        if(WIN32)
            target_link_libraries(native_diagnostics_state_smoke PRIVATE psapi)
        endif()
        add_test(NAME native_diagnostics_state_smoke COMMAND native_diagnostics_state_smoke)
        add_executable(native_diagnostics_c_abi_smoke tests/native_diagnostics_c_abi_smoke.c)
        target_link_libraries(native_diagnostics_c_abi_smoke PRIVATE guance_windows_diagnostics)
        guance_enable_assertions(native_diagnostics_c_abi_smoke)
        add_test(NAME native_diagnostics_c_abi_smoke COMMAND native_diagnostics_c_abi_smoke)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_diagnostics_state_smoke native_diagnostics_c_abi_smoke)
        if(WIN32)
            add_executable(native_diagnostics_transport_smoke tests/native_diagnostics_transport_smoke.cpp
                src/self_traffic.cpp src/diagnostics_collector.cpp src/transport.cpp
                src/deflate.cpp src/line_protocol.cpp src/resource_collection.cpp)
            target_link_libraries(native_diagnostics_transport_smoke PRIVATE ws2_32 winhttp bcrypt)
            target_include_directories(native_diagnostics_transport_smoke PRIVATE include src)
            target_compile_definitions(native_diagnostics_transport_smoke PRIVATE
                GUANCE_WINDOWS_NATIVE_STATIC=1 GUANCE_DIAGNOSTICS_STATIC=1
                GUANCE_WINDOWS_REPLAY_COMPONENT=1 GUANCE_WINDOWS_NATIVE_WINDOWS=1)
            target_compile_features(native_diagnostics_transport_smoke PRIVATE cxx_std_17)
            guance_enable_assertions(native_diagnostics_transport_smoke)
            add_test(NAME native_diagnostics_transport_smoke COMMAND native_diagnostics_transport_smoke)
            set_tests_properties(native_diagnostics_transport_smoke PROPERTIES TIMEOUT 60)
            list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_diagnostics_transport_smoke)
            if(BUILD_SHARED_LIBS)
                add_executable(native_diagnostics_unload_smoke tests/native_diagnostics_unload_smoke.cpp)
                target_compile_features(native_diagnostics_unload_smoke PRIVATE cxx_std_17)
                target_include_directories(native_diagnostics_unload_smoke PRIVATE include)
                guance_enable_assertions(native_diagnostics_unload_smoke)
                add_test(NAME native_diagnostics_unload_smoke COMMAND native_diagnostics_unload_smoke $<TARGET_FILE:guance_windows_diagnostics>)
                list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_diagnostics_unload_smoke)
            endif()
        endif()
    endif()
endif()

if(WIN32 AND GUANCE_WINDOWS_NATIVE_BUILD_ELECTRON_BRIDGE)
    add_executable(guance_windows_electron_bridge src/electron_bridge_host.cpp)
    target_include_directories(guance_windows_electron_bridge PRIVATE include)
    target_compile_features(guance_windows_electron_bridge PRIVATE cxx_std_17)
    target_compile_definitions(guance_windows_electron_bridge PRIVATE
        WINVER=0x0601
        _WIN32_WINNT=0x0601)
    target_link_libraries(guance_windows_electron_bridge PRIVATE guance_windows_native)
    set_target_properties(guance_windows_electron_bridge PROPERTIES
        OUTPUT_NAME guance_windows_electron_bridge)

    add_executable(
        guance_windows_electron_native_owned_host
        src/electron_native_owned_host.cpp)
    target_include_directories(
        guance_windows_electron_native_owned_host
        PRIVATE include)
    target_compile_features(
        guance_windows_electron_native_owned_host
        PRIVATE cxx_std_17)
    target_compile_definitions(
        guance_windows_electron_native_owned_host
        PRIVATE WINVER=0x0601 _WIN32_WINNT=0x0601)
    target_link_libraries(
        guance_windows_electron_native_owned_host
        PRIVATE guance_windows_native)

    if(BUILD_TESTING)
        add_executable(
            native_electron_owned_host_smoke
            tests/native_electron_owned_host_smoke.cpp)
        target_compile_features(
            native_electron_owned_host_smoke
            PRIVATE cxx_std_17)
        guance_enable_assertions(native_electron_owned_host_smoke)
        add_dependencies(
            native_electron_owned_host_smoke
            guance_windows_electron_native_owned_host)
        add_test(
            NAME native_electron_owned_host_smoke
            COMMAND native_electron_owned_host_smoke)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS
            native_electron_owned_host_smoke)
    endif()

    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS
        guance_windows_electron_bridge
        guance_windows_electron_native_owned_host)
endif()

if(BUILD_TESTING)
    add_executable(native_cache_ownership_smoke tests/native_cache_ownership_smoke.cpp src/queue_store.cpp)
    target_include_directories(native_cache_ownership_smoke PRIVATE include src)
    target_compile_features(native_cache_ownership_smoke PRIVATE cxx_std_17)
    add_test(NAME native_cache_isolation COMMAND native_cache_ownership_smoke)
    add_test(NAME native_cache_live_lease COMMAND native_cache_ownership_smoke live)
    add_test(NAME native_cache_process_lease COMMAND native_cache_ownership_smoke process)
    set_tests_properties(native_cache_process_lease PROPERTIES TIMEOUT 45)

    add_executable(native_anonymous_user_id_smoke
        tests/native_anonymous_user_id_smoke.cpp
        src/anonymous_user_id.cpp
        src/line_protocol.cpp
        src/queue_store.cpp)
    target_include_directories(native_anonymous_user_id_smoke PRIVATE include src)
    target_compile_features(native_anonymous_user_id_smoke PRIVATE cxx_std_17)
    guance_enable_assertions(native_anonymous_user_id_smoke)
    add_test(NAME native_anonymous_user_id_smoke COMMAND native_anonymous_user_id_smoke)

    add_executable(native_application_launch_state_smoke
        tests/native_application_launch_state_smoke.cpp
        src/application_launch_state.cpp)
    target_include_directories(native_application_launch_state_smoke PRIVATE src)
    target_compile_features(native_application_launch_state_smoke PRIVATE cxx_std_17)
    guance_enable_assertions(native_application_launch_state_smoke)
    add_test(
        NAME native_application_launch_state_smoke
        COMMAND native_application_launch_state_smoke)

    add_executable(native_deflate_smoke
        tests/native_deflate_smoke.cpp
        src/deflate.cpp)
    target_include_directories(native_deflate_smoke PRIVATE src tests)
    target_compile_features(native_deflate_smoke PRIVATE cxx_std_17)
    guance_enable_assertions(native_deflate_smoke)
    add_test(NAME native_deflate_smoke COMMAND native_deflate_smoke)

    add_executable(native_line_protocol_smoke
        tests/native_line_protocol_smoke.cpp
        src/line_protocol.cpp)
    target_include_directories(native_line_protocol_smoke PRIVATE include src)
    target_compile_features(native_line_protocol_smoke PRIVATE cxx_std_17)
    add_test(NAME native_line_protocol_smoke COMMAND native_line_protocol_smoke)

    add_executable(native_line_boundary_smoke
        tests/native_line_boundary_smoke.cpp
        src/line_protocol.cpp
        src/queue_store.cpp)
    target_include_directories(native_line_boundary_smoke PRIVATE include src)
    target_compile_features(native_line_boundary_smoke PRIVATE cxx_std_17)
    add_test(NAME native_line_boundary_smoke COMMAND native_line_boundary_smoke)
    add_test(NAME native_invalid_record_smoke COMMAND native_line_boundary_smoke raw)
    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_line_boundary_smoke)

    add_executable(native_monitoring_state_smoke
        tests/native_monitoring_state_smoke.cpp
        src/crash_envelope.cpp
        src/hang_state_machine.cpp)
    target_include_directories(native_monitoring_state_smoke PRIVATE include src)
    target_compile_features(native_monitoring_state_smoke PRIVATE cxx_std_17)
    add_test(NAME native_monitoring_state_smoke COMMAND native_monitoring_state_smoke)

    add_executable(native_resource_collection_state_smoke
        tests/native_resource_collection_state_smoke.cpp
        src/resource_collection.cpp)
    target_include_directories(native_resource_collection_state_smoke PRIVATE include src)
    target_compile_features(native_resource_collection_state_smoke PRIVATE cxx_std_17)
    add_test(NAME native_resource_collection_state_smoke COMMAND native_resource_collection_state_smoke)

    add_executable(native_trace_context_smoke
        tests/native_trace_context_smoke.cpp
        src/trace_context.cpp)
    target_include_directories(native_trace_context_smoke PRIVATE include src)
    target_compile_features(native_trace_context_smoke PRIVATE cxx_std_17)
    guance_enable_assertions(native_trace_context_smoke)
    add_test(NAME native_trace_context_smoke COMMAND native_trace_context_smoke)

    add_executable(native_batch_queue_smoke
        tests/native_batch_queue_smoke.cpp
        src/queue_store.cpp)
    target_include_directories(native_batch_queue_smoke PRIVATE include src)
    target_compile_features(native_batch_queue_smoke PRIVATE cxx_std_17)
    guance_enable_assertions(native_batch_queue_smoke)
    add_test(NAME native_batch_queue_smoke COMMAND native_batch_queue_smoke)
    foreach(scenario durability rename missing)
        add_test(NAME native_queue_recovery_${scenario} COMMAND native_batch_queue_smoke ${scenario})
    endforeach()

    add_executable(native_async_persistence_smoke
        tests/native_async_persistence_smoke.cpp
        src/async_persistence.cpp
        src/queue_store.cpp)
    target_include_directories(native_async_persistence_smoke PRIVATE include src)
    target_compile_features(native_async_persistence_smoke PRIVATE cxx_std_17)
    guance_enable_assertions(native_async_persistence_smoke)
    add_test(NAME native_async_persistence_smoke COMMAND native_async_persistence_smoke)

    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS
        native_anonymous_user_id_smoke
        native_application_launch_state_smoke
        native_deflate_smoke
        native_line_protocol_smoke
        native_monitoring_state_smoke
        native_resource_collection_state_smoke
        native_trace_context_smoke
        native_batch_queue_smoke
        native_async_persistence_smoke)

    if(WIN32)
        add_executable(native_context_concurrency_smoke tests/native_context_concurrency_smoke.cpp)
        target_include_directories(native_context_concurrency_smoke PRIVATE include)
        target_compile_features(native_context_concurrency_smoke PRIVATE cxx_std_17)
        guance_enable_assertions(native_context_concurrency_smoke)
        target_link_libraries(native_context_concurrency_smoke PRIVATE guance_windows_native)
        add_test(NAME native_context_concurrency_smoke COMMAND native_context_concurrency_smoke)
        set_tests_properties(native_context_concurrency_smoke PROPERTIES TIMEOUT 90)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_context_concurrency_smoke)

        add_executable(native_resource_id_smoke tests/native_resource_id_smoke.cpp)
        target_compile_features(native_resource_id_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_resource_id_smoke PRIVATE guance_windows_native)
        foreach(scenario manual automatic filtered eviction)
            add_test(NAME native_resource_id_${scenario} COMMAND native_resource_id_smoke ${scenario})
        endforeach()
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_resource_id_smoke)

        # Exercise the internal diagnostics without adding test exports to the SDK DLL.
        add_executable(native_resource_capacity_smoke
            tests/native_resource_capacity_smoke.cpp $<TARGET_OBJECTS:guance_windows_native>)
        target_include_directories(native_resource_capacity_smoke PRIVATE include src)
        target_compile_features(native_resource_capacity_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_resource_capacity_smoke PRIVATE
            $<TARGET_PROPERTY:guance_windows_native,LINK_LIBRARIES> psapi)
        foreach(scenario growth oldest concurrent paired)
            add_test(NAME native_resource_capacity_${scenario} COMMAND native_resource_capacity_smoke ${scenario})
        endforeach()
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_resource_capacity_smoke)

        add_executable(
            native_application_launch_auto_smoke
            tests/native_application_launch_auto_smoke.cpp)
        target_include_directories(
            native_application_launch_auto_smoke
            PRIVATE include)
        target_compile_features(
            native_application_launch_auto_smoke
            PRIVATE cxx_std_17)
        guance_enable_assertions(native_application_launch_auto_smoke)
        target_link_libraries(
            native_application_launch_auto_smoke
            PRIVATE guance_windows_native user32)
        add_test(
            NAME native_application_launch_auto_smoke
            COMMAND native_application_launch_auto_smoke)

        add_executable(
            native_electron_bridge_server_smoke
            tests/native_electron_bridge_server_smoke.cpp)
        target_include_directories(
            native_electron_bridge_server_smoke
            PRIVATE include)
        target_compile_features(
            native_electron_bridge_server_smoke
            PRIVATE cxx_std_17)
        guance_enable_assertions(native_electron_bridge_server_smoke)
        target_link_libraries(
            native_electron_bridge_server_smoke
            PRIVATE guance_windows_native)
        add_test(
            NAME native_electron_bridge_server_smoke
            COMMAND native_electron_bridge_server_smoke)

        add_executable(native_browser_bridge_smoke tests/native_browser_bridge_smoke.cpp)
        target_include_directories(native_browser_bridge_smoke PRIVATE include)
        target_compile_features(native_browser_bridge_smoke PRIVATE cxx_std_17)
        target_compile_definitions(native_browser_bridge_smoke PRIVATE
            GUANCE_WINDOWS_NATIVE_TEST_REPLAY=$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_REPLAY}>)
        target_link_libraries(native_browser_bridge_smoke PRIVATE guance_windows_native)
        if(TARGET guance_windows_replay)
            add_dependencies(native_browser_bridge_smoke guance_windows_replay)
        endif()
        add_test(NAME native_browser_bridge_smoke COMMAND native_browser_bridge_smoke)

        add_executable(native_sdk_package_info_smoke tests/native_sdk_package_info_smoke.cpp)
        target_include_directories(native_sdk_package_info_smoke PRIVATE include)
        target_compile_features(native_sdk_package_info_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_sdk_package_info_smoke PRIVATE guance_windows_native)
        add_test(NAME native_sdk_package_info_smoke COMMAND native_sdk_package_info_smoke)

        add_executable(native_monitoring_abi_smoke tests/native_monitoring_abi_smoke.cpp)
        target_include_directories(native_monitoring_abi_smoke PRIVATE include)
        target_compile_features(native_monitoring_abi_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_monitoring_abi_smoke PRIVATE guance_windows_native)
        add_test(NAME native_monitoring_abi_smoke COMMAND native_monitoring_abi_smoke)

        add_executable(native_monitoring_c_abi_smoke tests/native_monitoring_c_abi_smoke.c)
        target_include_directories(native_monitoring_c_abi_smoke PRIVATE include)
        target_compile_features(native_monitoring_c_abi_smoke PRIVATE c_std_11)
        target_compile_definitions(native_monitoring_c_abi_smoke PRIVATE
            GUANCE_WINDOWS_NATIVE_TEST_REPLAY=$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_REPLAY}>)
        guance_enable_assertions(native_monitoring_c_abi_smoke)
        target_link_libraries(native_monitoring_c_abi_smoke PRIVATE guance_windows_native)
        if(TARGET guance_windows_replay)
            add_dependencies(native_monitoring_c_abi_smoke guance_windows_replay)
        endif()
        add_test(NAME native_monitoring_c_abi_smoke COMMAND native_monitoring_c_abi_smoke)

        add_executable(native_view_lifecycle_smoke tests/native_view_lifecycle_smoke.cpp)
        target_include_directories(native_view_lifecycle_smoke PRIVATE include)
        target_compile_features(native_view_lifecycle_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_view_lifecycle_smoke PRIVATE guance_windows_native)
        add_test(NAME native_view_lifecycle_smoke COMMAND native_view_lifecycle_smoke)

        add_executable(native_action_lifecycle_smoke tests/native_action_lifecycle_smoke.cpp)
        target_include_directories(native_action_lifecycle_smoke PRIVATE include)
        target_compile_features(native_action_lifecycle_smoke PRIVATE cxx_std_17)
        guance_enable_assertions(native_action_lifecycle_smoke)
        target_link_libraries(native_action_lifecycle_smoke PRIVATE guance_windows_native)
        add_test(NAME native_action_lifecycle_smoke COMMAND native_action_lifecycle_smoke)

        add_executable(native_ui_hang_smoke tests/native_ui_hang_smoke.cpp)
        target_include_directories(native_ui_hang_smoke PRIVATE include)
        target_compile_features(native_ui_hang_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_ui_hang_smoke PRIVATE guance_windows_native user32)
        add_test(NAME native_ui_hang_smoke COMMAND native_ui_hang_smoke)

        add_executable(native_crash_recovery_smoke tests/native_crash_recovery_smoke.cpp)
        target_include_directories(native_crash_recovery_smoke PRIVATE include)
        target_compile_features(native_crash_recovery_smoke PRIVATE cxx_std_17)
        target_link_libraries(native_crash_recovery_smoke PRIVATE guance_windows_native)
        add_test(NAME native_crash_recovery_smoke COMMAND native_crash_recovery_smoke)

        if(TARGET guance_windows_replay)
            add_executable(native_win32_replay_smoke tests/native_win32_replay_smoke.cpp)
            target_include_directories(native_win32_replay_smoke PRIVATE include)
            target_compile_features(native_win32_replay_smoke PRIVATE cxx_std_17)
            guance_enable_assertions(native_win32_replay_smoke)
            target_link_libraries(native_win32_replay_smoke PRIVATE guance_windows_native ws2_32)
            add_dependencies(native_win32_replay_smoke guance_windows_replay)
            add_test(NAME native_win32_replay_smoke COMMAND native_win32_replay_smoke)
            list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS native_win32_replay_smoke)
        endif()

        add_executable(native_winhttp_resource_smoke tests/native_winhttp_resource_smoke.cpp)
        target_include_directories(native_winhttp_resource_smoke PRIVATE include)
        target_compile_features(native_winhttp_resource_smoke PRIVATE cxx_std_17)
        guance_enable_assertions(native_winhttp_resource_smoke)
        target_link_libraries(native_winhttp_resource_smoke PRIVATE
            guance_windows_native
            winhttp
            ws2_32)
        add_test(NAME native_winhttp_resource_smoke COMMAND native_winhttp_resource_smoke)

        add_executable(native_trace_live_acceptance EXCLUDE_FROM_ALL
            tests/native_trace_live_acceptance.cpp)
        target_include_directories(native_trace_live_acceptance PRIVATE include)
        target_compile_features(native_trace_live_acceptance PRIVATE cxx_std_17)
        target_link_libraries(native_trace_live_acceptance PRIVATE
            guance_windows_native
            winhttp)

        add_executable(native_compression_live_acceptance EXCLUDE_FROM_ALL
            tests/native_compression_live_acceptance.cpp)
        target_include_directories(native_compression_live_acceptance PRIVATE include)
        target_compile_features(native_compression_live_acceptance PRIVATE cxx_std_17)
        target_link_libraries(native_compression_live_acceptance PRIVATE
            guance_windows_native)

        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS
            native_application_launch_auto_smoke
            native_electron_bridge_server_smoke
            native_browser_bridge_smoke
            native_sdk_package_info_smoke
            native_monitoring_abi_smoke
            native_monitoring_c_abi_smoke
            native_view_lifecycle_smoke
            native_action_lifecycle_smoke
            native_ui_hang_smoke
            native_crash_recovery_smoke
            native_winhttp_resource_smoke
            native_compression_live_acceptance
            native_trace_live_acceptance)
    endif()
endif()

if(WIN32 AND GUANCE_WINDOWS_NATIVE_STAGE_RUNTIME)
    if(NOT GUANCE_WINDOWS_NATIVE_RUNTIME_ARCH MATCHES "^(x64|x86|arm64)$")
        message(FATAL_ERROR
            "GUANCE_WINDOWS_NATIVE_RUNTIME_ARCH must be x64, x86, or arm64")
    endif()
    set(GUANCE_WINDOWS_NATIVE_RUNTIME_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/bin/win-${GUANCE_WINDOWS_NATIVE_RUNTIME_ARCH}")
    foreach(target_name IN LISTS GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS)
        set_target_properties(${target_name} PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${GUANCE_WINDOWS_NATIVE_RUNTIME_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_DEBUG "${GUANCE_WINDOWS_NATIVE_RUNTIME_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_RELEASE "${GUANCE_WINDOWS_NATIVE_RUNTIME_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "${GUANCE_WINDOWS_NATIVE_RUNTIME_DIR}"
            RUNTIME_OUTPUT_DIRECTORY_MINSIZEREL "${GUANCE_WINDOWS_NATIVE_RUNTIME_DIR}")
    endforeach()
endif()

install(TARGETS guance_windows_native
    EXPORT GuanceWindowsNativeTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
if(TARGET guance_windows_diagnostics)
    install(TARGETS guance_windows_diagnostics
        EXPORT GuanceWindowsNativeTargets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
        INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endif()
if(TARGET guance_windows_replay)
    install(TARGETS guance_windows_replay
        EXPORT GuanceWindowsNativeTargets
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
        LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
        ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR})
endif()
if(TARGET guance_windows_electron_bridge)
    install(TARGETS guance_windows_electron_bridge
        RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING
        PATTERN "*.h"
        PATTERN "*.hpp")

set(GUANCE_WINDOWS_NATIVE_INSTALL_CMAKEDIR
    "${CMAKE_INSTALL_LIBDIR}/cmake/GuanceWindowsNative")
configure_package_config_file(
    cmake/NativeSdkConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/GuanceWindowsNativeConfig.cmake"
    INSTALL_DESTINATION "${GUANCE_WINDOWS_NATIVE_INSTALL_CMAKEDIR}")
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/GuanceWindowsNativeConfigVersion.cmake"
    VERSION "${PROJECT_VERSION}"
    COMPATIBILITY SameMajorVersion)

install(EXPORT GuanceWindowsNativeTargets
    FILE GuanceWindowsNativeTargets.cmake
    NAMESPACE Guance::
    DESTINATION "${GUANCE_WINDOWS_NATIVE_INSTALL_CMAKEDIR}")
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/GuanceWindowsNativeConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/GuanceWindowsNativeConfigVersion.cmake"
    DESTINATION "${GUANCE_WINDOWS_NATIVE_INSTALL_CMAKEDIR}")
