if(NOT TARGET guance_windows_native)
    message(FATAL_ERROR "Guance.Windows.Qt must be built with Guance.Windows.Native")
endif()
if(NOT WIN32 OR NOT MSVC OR MSVC_VERSION LESS 1920)
    message(FATAL_ERROR "Guance.Windows.Qt currently supports Windows with MSVC 2019 or newer")
endif()

find_package(QT NAMES Qt6 Qt5 REQUIRED COMPONENTS Core)
find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Core)
if(QT_VERSION_MAJOR EQUAL 5 AND Qt5Core_VERSION VERSION_LESS 5.15)
    message(FATAL_ERROR "Guance Windows Qt requires Qt 5.15 or Qt 6")
endif()
set(GUANCE_WINDOWS_NATIVE_QT_VERSION_MAJOR "${QT_VERSION_MAJOR}" PARENT_SCOPE)

set(GUANCE_WINDOWS_QT_SOURCES
    include/guance_qt.hpp
    include/guance_qt_export.h
    src/guance_qt.cpp)
set(GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES Qt${QT_VERSION_MAJOR}::Core)
set(GUANCE_WINDOWS_QT_COMPONENT_TARGETS)
set(GUANCE_WINDOWS_QT_DEFINITIONS)

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Gui Widgets)
    list(APPEND GUANCE_WINDOWS_QT_SOURCES
        include/guance_qt_widgets.hpp
        src/guance_qt_delegate_replay.hpp
        src/guance_qt_widgets_replay.hpp
        src/guance_qt_widgets.cpp)
    list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Widgets)
    list(APPEND GUANCE_WINDOWS_QT_DEFINITIONS GUANCE_WINDOWS_QT_HAS_WIDGETS=1)
endif()

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Gui Qml Quick)
    list(APPEND GUANCE_WINDOWS_QT_SOURCES
        include/guance_qt_qml.hpp
        src/guance_qt_qml.cpp)
    list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES
        Qt${QT_VERSION_MAJOR}::Gui
        Qt${QT_VERSION_MAJOR}::Qml
        Qt${QT_VERSION_MAJOR}::Quick)
    list(APPEND GUANCE_WINDOWS_QT_DEFINITIONS GUANCE_WINDOWS_QT_HAS_QML=1)
    if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS)
        find_package(Qt${QT_VERSION_MAJOR}QuickWidgets QUIET)
        if(TARGET Qt${QT_VERSION_MAJOR}::QuickWidgets)
            list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES Qt${QT_VERSION_MAJOR}::QuickWidgets)
            list(APPEND GUANCE_WINDOWS_QT_DEFINITIONS GUANCE_WINDOWS_QT_HAS_QUICK_WIDGETS=1)
        endif()
    endif()
endif()

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS Network)
    list(APPEND GUANCE_WINDOWS_QT_SOURCES
        include/guance_qt_network.hpp
        src/guance_qt_network.cpp)
    list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES Qt${QT_VERSION_MAJOR}::Network)
    list(APPEND GUANCE_WINDOWS_QT_DEFINITIONS GUANCE_WINDOWS_QT_HAS_NETWORK=1)
endif()

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
    find_package(Qt${QT_VERSION_MAJOR} REQUIRED COMPONENTS WebChannel Widgets)
    if(QT_VERSION_MAJOR EQUAL 6)
        find_package(Qt6 REQUIRED COMPONENTS WebEngineCore WebEngineWidgets)
        list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES
            Qt6::WebEngineCore
            Qt6::WebEngineWidgets)
    else()
        find_package(Qt5 REQUIRED COMPONENTS WebEngineWidgets)
        list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES Qt5::WebEngineWidgets)
    endif()
    list(APPEND GUANCE_WINDOWS_QT_SOURCES
        include/guance_qt_webengine.hpp
        src/guance_qt_webengine.cpp)
    list(APPEND GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES
        Qt${QT_VERSION_MAJOR}::WebChannel
        Qt${QT_VERSION_MAJOR}::Widgets)
    list(APPEND GUANCE_WINDOWS_QT_DEFINITIONS GUANCE_WINDOWS_QT_HAS_WEBENGINE=1)
endif()

add_library(guance_windows_qt ${GUANCE_WINDOWS_QT_SOURCES})
add_library(Guance::WindowsQt ALIAS guance_windows_qt)
set_target_properties(guance_windows_qt PROPERTIES
    AUTOMOC ON
    EXPORT_NAME WindowsQt
    OUTPUT_NAME guance_windows_qt
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
    VERSION "${PROJECT_VERSION}"
    SOVERSION "${PROJECT_VERSION_MAJOR}")
list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS guance_windows_qt)
target_compile_features(guance_windows_qt PUBLIC cxx_std_17)
target_include_directories(guance_windows_qt
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    PRIVATE src)
target_compile_definitions(guance_windows_qt
    PRIVATE
        GUANCE_WINDOWS_QT_BUILDING_DLL=1
        GUANCE_WINDOWS_QT_WIDGETS_BUILDING_DLL=1
        GUANCE_WINDOWS_QT_QML_BUILDING_DLL=1
        GUANCE_WINDOWS_QT_NETWORK_BUILDING_DLL=1
        GUANCE_WINDOWS_QT_WEBENGINE_BUILDING_DLL=1
        ${GUANCE_WINDOWS_QT_DEFINITIONS}
    PUBLIC
        $<$<NOT:$<BOOL:${BUILD_SHARED_LIBS}>>:GUANCE_WINDOWS_QT_STATIC=1>)
target_link_libraries(guance_windows_qt
    PUBLIC
        guance_windows_native
        Qt${QT_VERSION_MAJOR}::Core
    PRIVATE ${GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES})
if(TARGET Qt${QT_VERSION_MAJOR}::QuickWidgets AND BUILD_SHARED_LIBS)
    target_link_options(guance_windows_qt PRIVATE "/DELAYLOAD:$<TARGET_FILE_NAME:Qt${QT_VERSION_MAJOR}::QuickWidgets>")
    target_link_libraries(guance_windows_qt PRIVATE delayimp)
endif()

function(guance_add_qt_component component qt_target)
    string(TOLOWER "${component}" component_lower)
    add_library("guance_windows_qt_${component_lower}" INTERFACE)
    add_library("Guance::WindowsQt${component}" ALIAS "guance_windows_qt_${component_lower}")
    set_target_properties("guance_windows_qt_${component_lower}" PROPERTIES
        EXPORT_NAME "WindowsQt${component}")
    target_link_libraries("guance_windows_qt_${component_lower}" INTERFACE
        guance_windows_qt
        "${qt_target}")
    install(TARGETS "guance_windows_qt_${component_lower}"
        EXPORT GuanceWindowsNativeTargets)
endfunction()

guance_add_qt_component(Core "Qt${QT_VERSION_MAJOR}::Core")

if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS)
    guance_add_qt_component(Widgets "Qt${QT_VERSION_MAJOR}::Widgets")
endif()
if(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML)
    guance_add_qt_component(Qml "Qt${QT_VERSION_MAJOR}::Quick")
    add_library(guance_windows_qt_quick INTERFACE)
    add_library(Guance::WindowsQtQuick ALIAS guance_windows_qt_quick)
    set_target_properties(guance_windows_qt_quick PROPERTIES EXPORT_NAME WindowsQtQuick)
    target_link_libraries(guance_windows_qt_quick INTERFACE guance_windows_qt_qml)
    install(TARGETS guance_windows_qt_quick EXPORT GuanceWindowsNativeTargets)
endif()
if(GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK)
    guance_add_qt_component(Network "Qt${QT_VERSION_MAJOR}::Network")
endif()
if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
    if(QT_VERSION_MAJOR EQUAL 6)
        guance_add_qt_component(WebEngine "Qt6::WebEngineWidgets")
    else()
        guance_add_qt_component(WebEngine "Qt5::WebEngineWidgets")
    endif()
endif()

install(TARGETS guance_windows_qt
    EXPORT GuanceWindowsNativeTargets
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(DIRECTORY include/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp")

option(GUANCE_WINDOWS_QT_BUILD_CONTROL_GALLERY "Build the interactive Qt control regression gallery" OFF)
if(GUANCE_WINDOWS_QT_BUILD_CONTROL_GALLERY)
    if(NOT GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS OR NOT GUANCE_WINDOWS_NATIVE_BUILD_QT_QML OR NOT GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
        message(FATAL_ERROR "The control gallery needs Qt Widgets, QML and WebEngine capabilities")
    endif()
    add_executable(guance_qt_control_gallery tests/QtControlGallery/main.cpp)
    set_target_properties(guance_qt_control_gallery PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_compile_features(guance_qt_control_gallery PRIVATE cxx_std_17)
    target_compile_options(guance_qt_control_gallery PRIVATE /utf-8)
    target_link_libraries(guance_qt_control_gallery PRIVATE
        Guance::WindowsQtWidgets Guance::WindowsQtQml Guance::WindowsQtWebEngine)
    file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/$<CONFIG>/start-control-gallery.cmd" CONTENT
"@echo off\r\nsetlocal\r\nset \"PATH=$<TARGET_FILE_DIR:Qt${QT_VERSION_MAJOR}::Core>;%~dp0;%PATH%\"\r\nset \"QT_QUICK_BACKEND=\"\r\nset \"QSG_RENDER_LOOP=basic\"\r\nset \"QT_OPENGL=software\"\r\nset \"QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu\"\r\n\"%~dp0guance_qt_control_gallery.exe\" %*\r\n")
    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS guance_qt_control_gallery)
endif()

if(BUILD_TESTING)
    if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS AND GUANCE_WINDOWS_NATIVE_BUILD_QT_QML)
        # Compile private probes into the test only, without exporting them from the adapter.
        add_executable(qt_subscription_smoke tests/qt_subscription_smoke.cpp ${GUANCE_WINDOWS_QT_SOURCES})
        set_target_properties(qt_subscription_smoke PROPERTIES AUTOMOC ON RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        target_compile_features(qt_subscription_smoke PRIVATE cxx_std_17)
        target_include_directories(qt_subscription_smoke PRIVATE include src)
        target_compile_definitions(qt_subscription_smoke PRIVATE
            GUANCE_WINDOWS_QT_STATIC=1 GUANCE_QT_SUBSCRIPTION_TEST=1 ${GUANCE_WINDOWS_QT_DEFINITIONS})
        target_link_libraries(qt_subscription_smoke PRIVATE guance_windows_native ${GUANCE_WINDOWS_QT_PRIVATE_LIBRARIES})
        set(subscription_scenarios timers windows privacy encoding timeout_widgets timeout_qml)
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK)
            list(APPEND subscription_scenarios network finished)
        endif()
        foreach(scenario IN LISTS subscription_scenarios)
            add_test(NAME qt_subscription_${scenario} COMMAND qt_subscription_smoke ${scenario})
            set_tests_properties(qt_subscription_${scenario} PROPERTIES TIMEOUT 45
                ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software")
        endforeach()
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
            # Qt 5 WebEngine needs the Windows platform plugin to initialize text services.
            add_test(NAME qt_subscription_polling COMMAND qt_subscription_smoke polling)
            add_test(NAME qt_subscription_page COMMAND qt_subscription_smoke page)
            set_tests_properties(qt_subscription_polling qt_subscription_page PROPERTIES TIMEOUT 45
                ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_OPENGL=software;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")
        endif()
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_subscription_smoke)
    endif()

    add_executable(qt_core_smoke tests/qt_core_smoke.cpp)
    set_target_properties(qt_core_smoke PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
    target_compile_features(qt_core_smoke PRIVATE cxx_std_17)
    target_compile_definitions(qt_core_smoke PRIVATE
        GUANCE_WINDOWS_QT_TEST_REPLAY=$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_REPLAY}>)
    target_link_libraries(qt_core_smoke PRIVATE guance_windows_qt)
    if(GUANCE_WINDOWS_NATIVE_BUILD_REPLAY)
        add_dependencies(qt_core_smoke guance_windows_replay)
    endif()
    guance_enable_assertions(qt_core_smoke)
    add_test(NAME qt_core_smoke COMMAND qt_core_smoke)
    list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_core_smoke)
    if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
        add_executable(qt_webengine_replay_smoke tests/qt_webengine_replay_smoke.cpp)
        set_target_properties(qt_webengine_replay_smoke PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        target_compile_features(qt_webengine_replay_smoke PRIVATE cxx_std_17)
        target_compile_definitions(qt_webengine_replay_smoke PRIVATE
            GUANCE_WINDOWS_QT_TEST_REPLAY=$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_REPLAY}>)
        target_link_libraries(qt_webengine_replay_smoke PRIVATE Guance::WindowsQtWebEngine)
        guance_enable_assertions(qt_webengine_replay_smoke)
        if(GUANCE_WINDOWS_NATIVE_BUILD_REPLAY)
            add_dependencies(qt_webengine_replay_smoke guance_windows_replay)
        endif()
        add_test(NAME qt_webengine_replay_smoke COMMAND qt_webengine_replay_smoke)
        set_tests_properties(qt_webengine_replay_smoke PROPERTIES TIMEOUT 45
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_OPENGL=software;QTWEBENGINE_DISABLE_SANDBOX=1;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_webengine_replay_smoke)
        add_executable(qt_control_coverage_preview tests/qt_control_coverage_preview.cpp)
        set_target_properties(qt_control_coverage_preview PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        target_compile_features(qt_control_coverage_preview PRIVATE cxx_std_17)
        target_link_libraries(qt_control_coverage_preview PRIVATE Qt${QT_VERSION_MAJOR}::WebEngineWidgets)
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_control_coverage_preview)
    endif()
    if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WIDGETS)
        add_executable(qt_modules_smoke tests/qt_modules_smoke.cpp)
        set_target_properties(qt_modules_smoke PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        target_compile_features(qt_modules_smoke PRIVATE cxx_std_17)
        target_compile_definitions(qt_modules_smoke PRIVATE
            $<$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_QT_QML}>:GUANCE_WINDOWS_QT_TEST_QML=1>
            $<$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK}>:GUANCE_WINDOWS_QT_TEST_NETWORK=1>
            $<$<BOOL:${GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE}>:GUANCE_WINDOWS_QT_TEST_WEBENGINE=1>)
        target_link_libraries(qt_modules_smoke PRIVATE Guance::WindowsQtWidgets)
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML)
            target_link_libraries(qt_modules_smoke PRIVATE Guance::WindowsQtQml)
        endif()
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_NETWORK)
            target_link_libraries(qt_modules_smoke PRIVATE Guance::WindowsQtNetwork)
        endif()
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_WEBENGINE)
            target_link_libraries(qt_modules_smoke PRIVATE Guance::WindowsQtWebEngine)
        endif()
        guance_enable_assertions(qt_modules_smoke)
        add_test(NAME qt_modules_smoke COMMAND qt_modules_smoke)
        set_tests_properties(qt_modules_smoke PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_DISABLE_SANDBOX=1")
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_modules_smoke)
        add_executable(qt_replay_scene_smoke tests/qt_replay_scene_smoke.cpp)
        set_target_properties(qt_replay_scene_smoke PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        target_compile_features(qt_replay_scene_smoke PRIVATE cxx_std_17)
        target_link_libraries(qt_replay_scene_smoke PRIVATE Guance::WindowsQtWidgets)
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML)
            target_compile_definitions(qt_replay_scene_smoke PRIVATE GUANCE_WINDOWS_QT_TEST_QML=1)
            target_link_libraries(qt_replay_scene_smoke PRIVATE Guance::WindowsQtQml)
        endif()
        guance_enable_assertions(qt_replay_scene_smoke)
        add_test(NAME qt_replay_scene_smoke COMMAND qt_replay_scene_smoke)
        set_tests_properties(qt_replay_scene_smoke PROPERTIES TIMEOUT 30
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_BACKEND=software;QSG_RENDER_LOOP=basic;QT_OPENGL=software")
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_replay_scene_smoke)
        add_executable(qt_control_coverage tests/qt_control_coverage.cpp)
        set_target_properties(qt_control_coverage PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
        target_compile_features(qt_control_coverage PRIVATE cxx_std_17)
        target_compile_options(qt_control_coverage PRIVATE /utf-8)
        target_link_libraries(qt_control_coverage PRIVATE Guance::WindowsQtWidgets)
        if(GUANCE_WINDOWS_NATIVE_BUILD_QT_QML)
            target_compile_definitions(qt_control_coverage PRIVATE GUANCE_WINDOWS_QT_TEST_QML=1)
            target_link_libraries(qt_control_coverage PRIVATE Guance::WindowsQtQml)
        endif()
        guance_enable_assertions(qt_control_coverage)
        add_test(NAME qt_control_coverage COMMAND qt_control_coverage --verify)
        set_tests_properties(qt_control_coverage PROPERTIES TIMEOUT 90
            ENVIRONMENT "QT_QPA_PLATFORM=windows;QT_QUICK_BACKEND=software;QSG_RENDER_LOOP=basic;QT_OPENGL=software")
        list(APPEND GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS qt_control_coverage)
    endif()
endif()

include(tests/control_catalog.cmake)
foreach(target qt_control_coverage guance_qt_control_gallery)
    if(TARGET ${target})
        guance_enable_control_catalog(${target} VIDEO)
    endif()
endforeach()

set(GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS
    "${GUANCE_WINDOWS_NATIVE_LOCAL_TARGETS}"
    PARENT_SCOPE)
