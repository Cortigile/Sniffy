cmake_minimum_required(VERSION 3.21)


project(sniffy LANGUAGES C CXX)

set(SNIFFY_RELEASE_VERSION_FILE "${CMAKE_CURRENT_SOURCE_DIR}/../tools/release/versions.toml")
if(NOT EXISTS "${SNIFFY_RELEASE_VERSION_FILE}")
    message(FATAL_ERROR "Release version file not found: ${SNIFFY_RELEASE_VERSION_FILE}")
endif()

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${SNIFFY_RELEASE_VERSION_FILE}"
)

file(READ "${SNIFFY_RELEASE_VERSION_FILE}" SNIFFY_RELEASE_VERSION_CONTENT)
string(REGEX MATCH "\\[desktop\\][^[]*" SNIFFY_DESKTOP_SECTION "${SNIFFY_RELEASE_VERSION_CONTENT}")
if(NOT SNIFFY_DESKTOP_SECTION)
    message(FATAL_ERROR "Could not find [desktop] section in ${SNIFFY_RELEASE_VERSION_FILE}")
endif()

string(REGEX MATCH "version[ \t]*=[ \t]*\"([0-9]+\\.[0-9]+\\.[0-9]+)\"" SNIFFY_DESKTOP_VERSION_LINE "${SNIFFY_DESKTOP_SECTION}")
if(NOT SNIFFY_DESKTOP_VERSION_LINE)
    message(FATAL_ERROR "Could not read [desktop].version from ${SNIFFY_RELEASE_VERSION_FILE}")
endif()

set(SNIFFY_DESKTOP_VERSION "${CMAKE_MATCH_1}")
string(REGEX MATCH "^([0-9]+)\\.([0-9]+)\\.([0-9]+)$" SNIFFY_DESKTOP_VERSION_MATCH "${SNIFFY_DESKTOP_VERSION}")
if(NOT SNIFFY_DESKTOP_VERSION_MATCH)
    message(FATAL_ERROR "Desktop version must use semantic versioning X.Y.Z. Got: ${SNIFFY_DESKTOP_VERSION}")
endif()

set(SNIFFY_VERSION_MAJOR "${CMAKE_MATCH_1}")
set(SNIFFY_VERSION_MINOR "${CMAKE_MATCH_2}")
set(SNIFFY_VERSION_PATCH "${CMAKE_MATCH_3}")

string(REGEX MATCH "\\[compatibility\\][^[]*" SNIFFY_COMPATIBILITY_SECTION "${SNIFFY_RELEASE_VERSION_CONTENT}")
if(NOT SNIFFY_COMPATIBILITY_SECTION)
    message(FATAL_ERROR "Could not find [compatibility] section in ${SNIFFY_RELEASE_VERSION_FILE}")
endif()

string(REGEX MATCH "protocol_version[ \\t]*=[ \\t]*\"([0-9]+)\"" SNIFFY_PROTOCOL_VERSION_LINE "${SNIFFY_COMPATIBILITY_SECTION}")
if(NOT SNIFFY_PROTOCOL_VERSION_LINE)
    message(FATAL_ERROR "Could not read [compatibility].protocol_version from ${SNIFFY_RELEASE_VERSION_FILE}")
endif()

set(SNIFFY_PROTOCOL_VERSION "${CMAKE_MATCH_1}")
if(SNIFFY_PROTOCOL_VERSION LESS 1)
    message(FATAL_ERROR "Protocol version must be a positive integer. Got: ${SNIFFY_PROTOCOL_VERSION}")
endif()

message(STATUS "Building version: ${SNIFFY_DESKTOP_VERSION}")
message(STATUS "Supported firmware protocol version: ${SNIFFY_PROTOCOL_VERSION}")

# Use -O2 for release builds
set(CMAKE_C_FLAGS_RELEASE "-O2 -DNDEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "-O2 -DNDEBUG")

# Prefer a modern standard (Qt 6 itself is built with >= C++17)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Speed options (togglable)
option(SNIFFY_ENABLE_UNITY "Enable unity builds for faster compilation" OFF)
set(SNIFFY_UNITY_BATCH_SIZE "8" CACHE STRING "How many sources per unity translation unit")
option(SNIFFY_USE_PCH "Use precompiled headers" ON)
option(SNIFFY_FAST_RCC "Disable RCC compression for faster resource build" ON)

# Use ccache/sccache if available
find_program(SNIFFY_CCACHE_PROGRAM ccache)
find_program(SNIFFY_SCCACHE_PROGRAM sccache)
if(SNIFFY_CCACHE_PROGRAM)
    message(STATUS "Using ccache: ${SNIFFY_CCACHE_PROGRAM}")
    set(CMAKE_C_COMPILER_LAUNCHER   ${SNIFFY_CCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${SNIFFY_CCACHE_PROGRAM})
elseif(SNIFFY_SCCACHE_PROGRAM)
    message(STATUS "Using sccache: ${SNIFFY_SCCACHE_PROGRAM}")
    set(CMAKE_C_COMPILER_LAUNCHER   ${SNIFFY_SCCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${SNIFFY_SCCACHE_PROGRAM})
endif()

# Enable Qt's automatic processing
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

set(SNIFFY_MIN_QT_VERSION 6.2)
if(APPLE)
    set(SNIFFY_MIN_QT_VERSION 6.7) # DEPLOY_TOOL_OPTIONS in qt_generate_deploy_app_script
endif()

# WebAssembly (Qt for WebAssembly / Emscripten) build: same core + GUI sources, but the
# transport (Web Serial) and flasher come from platform/web instead of platform/native.
if(EMSCRIPTEN)
    set(SNIFFY_PLATFORM_WEB ON)
    find_package(Qt6 ${SNIFFY_MIN_QT_VERSION} REQUIRED COMPONENTS
        Core
        Gui
        Widgets
        Charts
        Network
    )
else()
    set(SNIFFY_PLATFORM_WEB OFF)
    find_package(Qt6 ${SNIFFY_MIN_QT_VERSION} REQUIRED COMPONENTS
        Core
        Gui
        Widgets
        PrintSupport
        SerialPort
        Charts
        OpenGLWidgets
        Network
    )
endif()

# Use Qt's standard project setup when available (Qt >= 6.3)
if(COMMAND qt_standard_project_setup)
    qt_standard_project_setup()
endif()

# Collect sources (cpp + c), UI files, and resources
file(GLOB_RECURSE CPP_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/flasher/*.cpp"
)
list(FILTER CPP_FILES EXCLUDE REGEX "/(build|build_ninja|cmake-build-debug|CMakeFiles)/")
# Platform selection: each platform compiles its own transport/flasher/services. Headers are
# filtered too, because AUTOMOC processes every listed header that contains Q_OBJECT.
if(SNIFFY_PLATFORM_WEB)
    # Desktop-only code: QtSerialPort stack, libusb/ST-Link, local-socket agent bridge, installer updater.
    set(SNIFFY_PLATFORM_EXCLUDES
        "/communication/(comms|serialLine|serialportreader|serialportwriter|devicescanner)\\.(cpp|h)$"
        "/flasher/stlink[^/]*\\.(cpp|h)$"
        "/agentbridge/"
        "/updates/appupdatemanager\\.(cpp|h)$"
        "/platform/native/"
    )
else()
    set(SNIFFY_PLATFORM_EXCLUDES "/platform/web/")
endif()
foreach(_exclude IN LISTS SNIFFY_PLATFORM_EXCLUDES)
    list(FILTER CPP_FILES EXCLUDE REGEX "${_exclude}")
endforeach()
file(GLOB_RECURSE C_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.c"
)
list(FILTER C_FILES EXCLUDE REGEX "/(build|build_ninja|cmake-build-debug|CMakeFiles)/")
file(GLOB_RECURSE UI_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.ui"
)
# Add headers to target sources for proper dependency tracking and IDE support
file(GLOB_RECURSE HDR_FILES CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/*.h"
    "${CMAKE_CURRENT_SOURCE_DIR}/*.hpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/flasher/*.h"
)
foreach(_exclude IN LISTS SNIFFY_PLATFORM_EXCLUDES)
    list(FILTER HDR_FILES EXCLUDE REGEX "${_exclude}")
endforeach()

set(QRC_FILES)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/graphics.qrc")
    list(APPEND QRC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/graphics.qrc")
endif()

# Windows Icon Resource
set(RC_FILES)
if(WIN32)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/sniffy_version.rc.in"
        "${CMAKE_CURRENT_BINARY_DIR}/sniffy_version.rc"
        @ONLY
    )
endif()

if(WIN32 AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/sniffy.rc")
    list(APPEND RC_FILES "${CMAKE_CURRENT_SOURCE_DIR}/sniffy.rc")
    list(APPEND RC_FILES "${CMAKE_CURRENT_BINARY_DIR}/sniffy_version.rc")
endif()

# Create the application target
if(COMMAND qt_add_executable)
    qt_add_executable(${PROJECT_NAME}
        MANUAL_FINALIZATION
        ${CPP_FILES}
        ${C_FILES}
        ${UI_FILES}
        ${HDR_FILES}
        ${QRC_FILES}
        ${RC_FILES}
    )
else()
    add_executable(${PROJECT_NAME}
        ${CPP_FILES}
        ${C_FILES}
        ${UI_FILES}
        ${HDR_FILES}
        ${QRC_FILES}
        ${RC_FILES}
    )
endif()

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

# Mirror qmake defines
target_compile_definitions(${PROJECT_NAME} PRIVATE
    QT_DEPRECATED_WARNINGS
    QT_NO_FOREACH
    APP_VERSION=\"${SNIFFY_DESKTOP_VERSION}\"
    SNIFFY_PROTOCOL_VERSION=${SNIFFY_PROTOCOL_VERSION}
)

# --- ST-Link & LibUSB Integration (desktop only; the browser build flashes through WebUSB) ---
if(SNIFFY_PLATFORM_WEB)
    set(EXTRA_LIBS)
elseif(WIN32)
    set(LIBUSB_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/libs/libusb")
    set(STLINK_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/libs/stlink")

    target_include_directories(${PROJECT_NAME} PRIVATE
        "${LIBUSB_ROOT}/include"
        "${LIBUSB_ROOT}/include/libusb-1.0"
        "${STLINK_ROOT}/include"
    )

    # Link libraries
    if(MSVC)
        set(LIBUSB_LIB "${LIBUSB_ROOT}/lib/libusb-1.0.lib")
        set(STLINK_LIB "${STLINK_ROOT}/lib/libstlink.a") 
    else()
        # MinGW: Link directly against the DLL if .a is missing or incompatible
        set(LIBUSB_LIB "${LIBUSB_ROOT}/bin/libusb-1.0.dll") 
        set(STLINK_LIB "${STLINK_ROOT}/lib/libstlink.a")
    endif()

    set(EXTRA_LIBS ${LIBUSB_LIB} ${STLINK_LIB})

    # Copy DLLs to output directory
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${LIBUSB_ROOT}/bin/libusb-1.0.dll"
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${STLINK_ROOT}/bin/libstlink.dll"
            $<TARGET_FILE_DIR:${PROJECT_NAME}>
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${STLINK_ROOT}/config/chips"
            "$<TARGET_FILE_DIR:${PROJECT_NAME}>/config/chips"
    )

elseif(UNIX)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
    if(DEFINED ENV{SNIFFY_STLINK_LIBRARY})
        set(STLINK_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/libs/stlink/include")
        set(STLINK_LIB "$ENV{SNIFFY_STLINK_LIBRARY}")
        if(NOT EXISTS "${STLINK_LIB}")
            message(FATAL_ERROR "Pinned ST-Link library not found: ${STLINK_LIB}")
        endif()
    else()
        find_library(STLINK_LIB NAMES stlink stlink-static REQUIRED)
        find_path(STLINK_INCLUDE_DIR stlink.h PATH_SUFFIXES stlink REQUIRED)
    endif()

    message(STATUS "Found libstlink: ${STLINK_LIB}")
    message(STATUS "Found stlink headers: ${STLINK_INCLUDE_DIR}")
    target_include_directories(${PROJECT_NAME} PRIVATE
        ${STLINK_INCLUDE_DIR}
    )
    set(EXTRA_LIBS ${STLINK_LIB} PkgConfig::LIBUSB)
endif()

if(SNIFFY_PLATFORM_WEB)
    target_compile_definitions(${PROJECT_NAME} PRIVATE SNIFFY_PLATFORM_WEB)
    target_link_libraries(${PROJECT_NAME} PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Charts
        Qt6::Network
    )
    # Web Serial transport (navigator.serial) and WebUSB ST-Link flasher implemented in JavaScript;
    # see platform/web/webserial.js, webusbflasher.js (C++ bridges) and webstlink.js (ST-Link driver).
    target_link_options(${PROJECT_NAME} PRIVATE
        "--js-library=${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webserial.js"
        "--js-library=${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webusbflasher.js"
        "--js-library=${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webstartup.js"
        "--pre-js=${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webstlink.js"
    )
    set_property(TARGET ${PROJECT_NAME} APPEND PROPERTY LINK_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webserial.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webusbflasher.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webstartup.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webstlink.js")
else()
target_link_libraries(${PROJECT_NAME} PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::PrintSupport
    Qt6::SerialPort
    Qt6::Charts
    Qt6::OpenGLWidgets
    Qt6::Network
    ${EXTRA_LIBS}
)
endif()

option(SNIFFY_BUILD_AUTH_TESTS "Build authentication regression tests" OFF)
if(SNIFFY_BUILD_AUTH_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_executable(authenticator_tests
        ../tests/authenticator_test.cpp
        auth/authenticator.cpp
        auth/authenticator.h
        app/customsettings.cpp
    )
    target_include_directories(authenticator_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(authenticator_tests PRIVATE
        APP_VERSION=\"${SNIFFY_DESKTOP_VERSION}\"
        SNIFFY_PROTOCOL_VERSION=${SNIFFY_PROTOCOL_VERSION}
    )
    target_link_libraries(authenticator_tests PRIVATE Qt6::Widgets Qt6::Network Qt6::Test)
    add_test(NAME authenticator_tests COMMAND authenticator_tests -o -,txt)
    set(DEVICE_AUTH_TEST_SOURCES ${CPP_FILES})
    list(FILTER DEVICE_AUTH_TEST_SOURCES EXCLUDE REGEX "/main\\.cpp$")
    add_executable(devicemediator_tests
        ../tests/devicemediator_test.cpp
        ${DEVICE_AUTH_TEST_SOURCES} ${C_FILES} ${UI_FILES} ${HDR_FILES} ${QRC_FILES}
    )
    get_target_property(DEVICE_AUTH_INCLUDES ${PROJECT_NAME} INCLUDE_DIRECTORIES)
    get_target_property(DEVICE_AUTH_DEFINITIONS ${PROJECT_NAME} COMPILE_DEFINITIONS)
    get_target_property(DEVICE_AUTH_LIBRARIES ${PROJECT_NAME} LINK_LIBRARIES)
    target_include_directories(devicemediator_tests PRIVATE ${DEVICE_AUTH_INCLUDES})
    target_compile_definitions(devicemediator_tests PRIVATE ${DEVICE_AUTH_DEFINITIONS})
    target_link_libraries(devicemediator_tests PRIVATE ${DEVICE_AUTH_LIBRARIES} Qt6::Test)
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(devicemediator_tests PRIVATE -Wa,-mbig-obj)
    endif()
    add_test(NAME devicemediator_tests COMMAND devicemediator_tests -platform offscreen -o -,txt)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        set_tests_properties(devicemediator_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>")
    endif()
endif()

option(SNIFFY_BUILD_PROTOCOL_CODEC_TESTS "Build protocol codec unit tests" OFF)
if(SNIFFY_BUILD_PROTOCOL_CODEC_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_executable(protocolcodec_tests
        ../tests/protocolcodec_test.cpp
        communication/protocolcodec.cpp
    )
    target_include_directories(protocolcodec_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(protocolcodec_tests PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME protocolcodec_tests COMMAND protocolcodec_tests -o -,txt)
endif()

option(SNIFFY_BUILD_BUS_TESTS "Build Bus instrument codec/controller unit tests" OFF)
if(SNIFFY_BUILD_BUS_TESTS AND SNIFFY_PLATFORM_WEB)
    file(GLOB bus_test_themes CONFIGURE_DEPENDS graphics/themes/*.cpp)
    qt_add_executable(bus_web_test
        ../tests/web/bus_web_test.cpp
        communication/itransport.cpp communication/devicedescriptor.cpp communication/protocolcodec.cpp
        platform/web/webtransport.cpp
        modules/numberparser.cpp
        modules/bus/buswire.cpp modules/bus/buscontroller.cpp modules/bus/busrecordmodel.cpp modules/bus/buswindow.cpp
        gui/widgetbuttons.cpp gui/widgetselection.cpp gui/widgetseparator.cpp gui/widgettab.cpp gui/widgettextinput.cpp
        graphics/graphics.cpp graphics/abstracttheme.cpp ${bus_test_themes} ${QRC_FILES}
    )
    target_include_directories(bus_web_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(bus_web_test PRIVATE Qt6::Widgets)
    target_link_options(bus_web_test PRIVATE
        "--js-library=${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webserial.js"
        "--pre-js=${CMAKE_CURRENT_SOURCE_DIR}/../spikes/wasm-webusb/mock-serial.js")
    set_property(TARGET bus_web_test APPEND PROPERTY LINK_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/platform/web/webserial.js"
        "${CMAKE_CURRENT_SOURCE_DIR}/../spikes/wasm-webusb/mock-serial.js")
elseif(SNIFFY_BUILD_BUS_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_executable(bus_tests
        ../tests/bus_test.cpp
        communication/protocolcodec.cpp
        modules/bus/buswire.cpp
        modules/bus/busrecordmodel.cpp
        modules/bus/buscontroller.cpp
    )
    target_include_directories(bus_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(bus_tests PRIVATE Qt6::Core Qt6::Test)
    add_test(NAME bus_tests COMMAND bus_tests -o -,txt)
endif()

option(SNIFFY_BUILD_WEBSTLINK_TESTS "Register the Node tests of the browser (WebUSB) ST-Link flasher" OFF)
if(SNIFFY_BUILD_WEBSTLINK_TESTS)
    find_program(NODE_EXECUTABLE node REQUIRED)
    enable_testing()
    add_test(NAME webstlink_tests
        COMMAND ${NODE_EXECUTABLE} --test ${CMAKE_CURRENT_SOURCE_DIR}/../tests/web/stlink/stlink.test.js)
endif()

option(SNIFFY_BUILD_SCOPE_TESTS "Build oscilloscope regression tests" OFF)
if(SNIFFY_BUILD_SCOPE_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    set(SCOPE_TEST_SOURCES ${CPP_FILES})
    list(FILTER SCOPE_TEST_SOURCES EXCLUDE REGEX "/main\\.cpp$")
    add_executable(scope_tests
        ../tests/scope_test.cpp
        ${SCOPE_TEST_SOURCES} ${C_FILES} ${UI_FILES} ${HDR_FILES} ${QRC_FILES}
    )
    get_target_property(SCOPE_INCLUDES ${PROJECT_NAME} INCLUDE_DIRECTORIES)
    get_target_property(SCOPE_DEFINITIONS ${PROJECT_NAME} COMPILE_DEFINITIONS)
    get_target_property(SCOPE_LIBRARIES ${PROJECT_NAME} LINK_LIBRARIES)
    target_include_directories(scope_tests PRIVATE ${SCOPE_INCLUDES})
    target_compile_definitions(scope_tests PRIVATE ${SCOPE_DEFINITIONS})
    target_link_libraries(scope_tests PRIVATE ${SCOPE_LIBRARIES} Qt6::Test)
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(scope_tests PRIVATE -Wa,-mbig-obj)
    endif()
    add_test(NAME scope_tests COMMAND scope_tests -platform offscreen -o -,txt)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        set_tests_properties(scope_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>"
        )
    endif()
endif()

option(SNIFFY_BUILD_ARBGENERATOR_TESTS "Build signal generator regression tests" OFF)
if(SNIFFY_BUILD_ARBGENERATOR_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    set(ARBGENERATOR_TEST_SOURCES ${CPP_FILES})
    list(FILTER ARBGENERATOR_TEST_SOURCES EXCLUDE REGEX "/main\\.cpp$")
    add_executable(arbgenerator_tests
        ../tests/arbgenerator_test.cpp
        ${ARBGENERATOR_TEST_SOURCES} ${C_FILES} ${UI_FILES} ${HDR_FILES} ${QRC_FILES}
    )
    get_target_property(SNIFFY_INCLUDES ${PROJECT_NAME} INCLUDE_DIRECTORIES)
    get_target_property(SNIFFY_DEFINITIONS ${PROJECT_NAME} COMPILE_DEFINITIONS)
    get_target_property(SNIFFY_LIBRARIES ${PROJECT_NAME} LINK_LIBRARIES)
    target_include_directories(arbgenerator_tests PRIVATE ${SNIFFY_INCLUDES})
    target_compile_definitions(arbgenerator_tests PRIVATE ${SNIFFY_DEFINITIONS})
    target_link_libraries(arbgenerator_tests PRIVATE ${SNIFFY_LIBRARIES} Qt6::Test)
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(arbgenerator_tests PRIVATE -Wa,-mbig-obj)
    endif()
    add_test(NAME arbgenerator_tests COMMAND arbgenerator_tests -platform offscreen -o -,txt)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        set_tests_properties(arbgenerator_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>"
        )
    endif()
endif()

option(SNIFFY_BUILD_PATTERNGENERATOR_TESTS "Build pattern generator regression tests" OFF)
if(SNIFFY_BUILD_PATTERNGENERATOR_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    set(PATTERNGENERATOR_TEST_SOURCES ${CPP_FILES})
    list(FILTER PATTERNGENERATOR_TEST_SOURCES EXCLUDE REGEX "/main\\.cpp$")
    add_executable(patterngenerator_tests
        ../tests/patterngenerator_test.cpp
        ${PATTERNGENERATOR_TEST_SOURCES} ${C_FILES} ${UI_FILES} ${HDR_FILES} ${QRC_FILES}
    )
    get_target_property(SNIFFY_INCLUDES ${PROJECT_NAME} INCLUDE_DIRECTORIES)
    get_target_property(SNIFFY_DEFINITIONS ${PROJECT_NAME} COMPILE_DEFINITIONS)
    get_target_property(SNIFFY_LIBRARIES ${PROJECT_NAME} LINK_LIBRARIES)
    target_include_directories(patterngenerator_tests PRIVATE ${SNIFFY_INCLUDES})
    target_compile_definitions(patterngenerator_tests PRIVATE ${SNIFFY_DEFINITIONS})
    target_link_libraries(patterngenerator_tests PRIVATE ${SNIFFY_LIBRARIES} Qt6::Test)
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(patterngenerator_tests PRIVATE -Wa,-mbig-obj)
    endif()
    add_test(NAME patterngenerator_tests COMMAND patterngenerator_tests -platform offscreen -o -,txt)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        set_tests_properties(patterngenerator_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>"
        )
    endif()
endif()

option(SNIFFY_BUILD_FREQUENCY_ANALYSIS_TESTS "Build frequency analysis regression tests" OFF)
if(SNIFFY_BUILD_FREQUENCY_ANALYSIS_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    add_executable(frequencyanalysis_engine_tests
        ../tests/frequencyanalysis_engine_test.cpp
        modules/frequencyanalysis/frequencyanalysisengine.cpp
        modules/arbgenerator/signalcreator.cpp
    )
    target_include_directories(frequencyanalysis_engine_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(frequencyanalysis_engine_tests PRIVATE Qt6::Core Qt6::Test)
    set(FREQUENCY_ANALYSIS_TEST_SOURCES ${CPP_FILES})
    list(FILTER FREQUENCY_ANALYSIS_TEST_SOURCES EXCLUDE REGEX "/main\\.cpp$")
    add_executable(frequencyanalysis_tests
        ../tests/frequencyanalysis_test.cpp
        ${FREQUENCY_ANALYSIS_TEST_SOURCES} ${C_FILES} ${UI_FILES} ${HDR_FILES} ${QRC_FILES}
    )
    get_target_property(FREQUENCY_ANALYSIS_INCLUDES ${PROJECT_NAME} INCLUDE_DIRECTORIES)
    get_target_property(FREQUENCY_ANALYSIS_DEFINITIONS ${PROJECT_NAME} COMPILE_DEFINITIONS)
    get_target_property(FREQUENCY_ANALYSIS_LIBRARIES ${PROJECT_NAME} LINK_LIBRARIES)
    target_include_directories(frequencyanalysis_tests PRIVATE ${FREQUENCY_ANALYSIS_INCLUDES})
    target_compile_definitions(frequencyanalysis_tests PRIVATE ${FREQUENCY_ANALYSIS_DEFINITIONS})
    target_link_libraries(frequencyanalysis_tests PRIVATE ${FREQUENCY_ANALYSIS_LIBRARIES} Qt6::Test)
    if(SNIFFY_USE_PCH)
        target_precompile_headers(frequencyanalysis_tests PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/cmake/pch.hpp>
        )
    endif()
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(frequencyanalysis_tests PRIVATE -Wa,-mbig-obj)
    endif()
    add_test(NAME frequencyanalysis_engine_tests COMMAND frequencyanalysis_engine_tests -o -,txt)
    add_test(NAME frequencyanalysis_tests COMMAND frequencyanalysis_tests -platform offscreen -o -,txt)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        set_tests_properties(frequencyanalysis_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>"
        )
    endif()
endif()

option(SNIFFY_BUILD_VOLTMETER_TESTS "Build voltmeter regression tests" OFF)
if(SNIFFY_BUILD_VOLTMETER_TESTS)
    find_package(Qt6 REQUIRED COMPONENTS Test)
    enable_testing()
    set(VOLTMETER_TEST_SOURCES ${CPP_FILES})
    list(FILTER VOLTMETER_TEST_SOURCES EXCLUDE REGEX "/main\\.cpp$")
    add_executable(voltmeter_tests
        ../tests/voltmeter_test.cpp
        ${VOLTMETER_TEST_SOURCES} ${C_FILES} ${UI_FILES} ${HDR_FILES} ${QRC_FILES}
    )
    get_target_property(SNIFFY_INCLUDES ${PROJECT_NAME} INCLUDE_DIRECTORIES)
    get_target_property(SNIFFY_DEFINITIONS ${PROJECT_NAME} COMPILE_DEFINITIONS)
    get_target_property(SNIFFY_LIBRARIES ${PROJECT_NAME} LINK_LIBRARIES)
    target_include_directories(voltmeter_tests PRIVATE ${SNIFFY_INCLUDES})
    target_compile_definitions(voltmeter_tests PRIVATE ${SNIFFY_DEFINITIONS})
    target_link_libraries(voltmeter_tests PRIVATE ${SNIFFY_LIBRARIES} Qt6::Test)
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        target_compile_options(voltmeter_tests PRIVATE -Wa,-mbig-obj)
    endif()
    add_test(NAME voltmeter_tests COMMAND voltmeter_tests -platform offscreen -o -,txt)
    if(TARGET Qt6::QOffscreenIntegrationPlugin)
        set_tests_properties(voltmeter_tests PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM_PLUGIN_PATH=$<TARGET_FILE_DIR:Qt6::QOffscreenIntegrationPlugin>"
        )
    endif()
endif()

# Windows GUI app (no console window)
set_target_properties(${PROJECT_NAME} PROPERTIES
    WIN32_EXECUTABLE TRUE
)

if(APPLE)
    set_target_properties(${PROJECT_NAME} PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_BUNDLE_NAME "Sniffy"
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.sniffy.sniffy"
        MACOSX_BUNDLE_BUNDLE_VERSION "${SNIFFY_DESKTOP_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${SNIFFY_DESKTOP_VERSION}"
    )
    file(GLOB SNIFFY_CHIP_FILES CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/libs/stlink/config/chips/*.chip"
    )
    set_source_files_properties(${SNIFFY_CHIP_FILES} PROPERTIES
        MACOSX_PACKAGE_LOCATION "Resources/chips"
    )
    target_sources(${PROJECT_NAME} PRIVATE ${SNIFFY_CHIP_FILES})
endif()

# Enable unity build (can significantly reduce compile time)
if(SNIFFY_ENABLE_UNITY)
    # On MinGW/GNU, very large unity objects may hit 'too many sections'. Use a smaller batch.
    if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
        if(NOT SNIFFY_UNITY_BATCH_SIZE)
            # MinGW's COFF object format has section limits; keep unity groups very small
            set(SNIFFY_UNITY_BATCH_SIZE 2)
        endif()
    endif()
    set_target_properties(${PROJECT_NAME} PROPERTIES
        UNITY_BUILD TRUE
        UNITY_BUILD_BATCH_SIZE ${SNIFFY_UNITY_BATCH_SIZE}
    )
endif()

# Speed up RCC by disabling compression (useful in Debug)
if(SNIFFY_FAST_RCC)
    set_property(TARGET ${PROJECT_NAME} PROPERTY AUTORCC_OPTIONS "-no-compress")
endif()

# Precompiled headers for commonly used APIs
if(SNIFFY_USE_PCH)
    # PCH only for C++ sources
    target_precompile_headers(${PROJECT_NAME} PRIVATE
        $<$<COMPILE_LANGUAGE:CXX>:${CMAKE_CURRENT_SOURCE_DIR}/cmake/pch.hpp>
    )
endif()

if(COMMAND qt_finalize_executable)
    qt_finalize_executable(${PROJECT_NAME})
endif()

if(SNIFFY_PLATFORM_WEB)
    # Replace Qt's default launch page after target finalization has generated its helpers.
    configure_file(platform/web/shell.html "${CMAKE_CURRENT_BINARY_DIR}/sniffy.html" COPYONLY)
    configure_file(graphics/common/logo_gray_full.png "${CMAKE_CURRENT_BINARY_DIR}/sniffy-logo.png" COPYONLY)
endif()

# Deploy Qt dependencies on Windows
if(WIN32)
    find_package(Qt6Core REQUIRED)
    get_target_property(_qmake_executable Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(_qt_bin_dir "${_qmake_executable}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${_qt_bin_dir}")
    
    if(WINDEPLOYQT_EXECUTABLE)
        add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
            COMMAND "${WINDEPLOYQT_EXECUTABLE}"
            "$<TARGET_FILE:${PROJECT_NAME}>"
            "--dir" "$<TARGET_FILE_DIR:${PROJECT_NAME}>"
            "--no-translations"
            "--compiler-runtime"
            COMMENT "Deploying Qt dependencies using windeployqt..."
        )
    endif()
endif()

# MinGW (GNU) assembler may hit 'too many sections'; enable big-obj to raise limits
if(WIN32 AND CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    target_compile_options(${PROJECT_NAME} PRIVATE -Wa,-mbig-obj)
endif()

# --- Installation & Deployment ---
include(GNUInstallDirs)

if(WIN32 OR APPLE)
    set(SNIFFY_LEGAL_INSTALL_DIR "licenses")
else()
    set(SNIFFY_LEGAL_INSTALL_DIR "${CMAKE_INSTALL_DOCDIR}")
endif()

# Ship the application's own license and all third-party legal materials with binary distributions.
install(FILES
    "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.txt"
    "${CMAKE_CURRENT_SOURCE_DIR}/THIRD-PARTY-NOTICES.md"
    DESTINATION "${SNIFFY_LEGAL_INSTALL_DIR}"
)

install(DIRECTORY
    "${CMAKE_CURRENT_SOURCE_DIR}/third-party-licenses"
    DESTINATION "${SNIFFY_LEGAL_INSTALL_DIR}"
)

# 1. Install the main executable
install(TARGETS ${PROJECT_NAME}
    RUNTIME DESTINATION bin
    BUNDLE DESTINATION .
)

if(APPLE)
    qt_generate_deploy_app_script(
        TARGET ${PROJECT_NAME}
        OUTPUT_SCRIPT SNIFFY_DEPLOY_SCRIPT
        DEPLOY_TOOL_OPTIONS "-codesign=-"
    )
    install(SCRIPT "${SNIFFY_DEPLOY_SCRIPT}")
endif()

if(UNIX AND NOT APPLE)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/sniffy.desktop.in"
        "${CMAKE_CURRENT_BINARY_DIR}/sniffy.desktop"
        @ONLY
    )

    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/sniffy.desktop"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/applications"
    )

    install(FILES
        "${CMAKE_CURRENT_SOURCE_DIR}/graphics/logo_color.png"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/icons/hicolor/512x512/apps"
        RENAME sniffy.png
    )

    # Install chip definitions in a standard Linux data location.
    install(DIRECTORY
        "${CMAKE_CURRENT_SOURCE_DIR}/libs/stlink/config/chips"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/sniffy"
    )
endif()

# 2. Install ST-Link & LibUSB DLLs and Configs
if(WIN32)
    # Install the required DLLs next to the executable
    install(FILES "${LIBUSB_ROOT}/bin/libusb-1.0.dll" DESTINATION bin)
    install(FILES "${STLINK_ROOT}/bin/libstlink.dll" DESTINATION bin)
    
    # Install ST-Link config folder structure (config/chips)
    install(DIRECTORY "${STLINK_ROOT}/config/chips" DESTINATION bin/config)

    # Optionally package vendor ST-Link Windows driver bundle (if provided in repo).
    # This is separate from libstlink and can be used on clean Windows machines.
    option(SNIFFY_REQUIRE_STLINK_DRIVERS "Require Windows ST-Link driver payload during packaging" OFF)
    set(SNIFFY_STLINK_DRIVER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/drivers/windows")
    if(EXISTS "${SNIFFY_STLINK_DRIVER_DIR}")
        install(DIRECTORY "${SNIFFY_STLINK_DRIVER_DIR}/" DESTINATION drivers/stlink)
        message(STATUS "Including ST-Link Windows driver payload: ${SNIFFY_STLINK_DRIVER_DIR}")
    elseif(SNIFFY_REQUIRE_STLINK_DRIVERS)
        message(FATAL_ERROR "Required ST-Link Windows driver payload not found at: ${SNIFFY_STLINK_DRIVER_DIR}")
    else()
        message(STATUS "ST-Link Windows driver payload not found at: ${SNIFFY_STLINK_DRIVER_DIR} (continuing without bundled drivers)")
    endif()
    
    # 3. Use windeployqt to automatically copy Qt DLLs during packaging
    # We re-find here to ensure variables are available in this scope/if block
    find_package(Qt6 COMPONENTS Core REQUIRED)
    get_target_property(QT_QMAKE_EXECUTABLE Qt6::qmake IMPORTED_LOCATION)
    get_filename_component(QT_BIN_DIR "${QT_QMAKE_EXECUTABLE}" DIRECTORY)
    find_program(WINDEPLOYQT_EXECUTABLE windeployqt HINTS "${QT_BIN_DIR}")

    if(WINDEPLOYQT_EXECUTABLE)
        install(CODE "
            message(STATUS \"Running windeployqt...\")
            execute_process(
                COMMAND \"${WINDEPLOYQT_EXECUTABLE}\"
                        --no-translations
                        --compiler-runtime
                        --no-opengl-sw
                        --dir \"\${CMAKE_INSTALL_PREFIX}/bin\"
                        \"\${CMAKE_INSTALL_PREFIX}/bin/${PROJECT_NAME}.exe\"
            )
        ")
    endif()
endif()

# --- CPack Setup (Installer Generation) ---
set(CPACK_PACKAGE_NAME "Sniffy")
set(CPACK_PACKAGE_VENDOR "Sniffy")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Sniffy Interface for Nucleo Boards")
set(CPACK_PACKAGE_CONTACT "support@sniffy.com")

# A custom CPack license can require interactive acceptance when mounting a DMG.
# On macOS, ship the license as an installed file instead.
if(NOT APPLE)
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/../LICENSE.txt")
endif()

set(CPACK_PACKAGE_VERSION_MAJOR "${SNIFFY_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${SNIFFY_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${SNIFFY_VERSION_PATCH}")

if(WIN32)
    # Use NSIS (Nullsoft Scriptable Install System) to create a .exe installer
    # AND WIX for .msi installer
    set(CPACK_GENERATOR "NSIS;WIX")
    set(CPACK_PACKAGE_INSTALL_DIRECTORY "Sniffy")
    set(CPACK_NSIS_DISPLAY_NAME "Sniffy")
    set(CPACK_NSIS_PACKAGE_NAME "Sniffy Installer")
    
    # Icons for Installer
    set(WIN_ICON "${CMAKE_CURRENT_SOURCE_DIR}/graphics/logo.ico")
    if(EXISTS "${WIN_ICON}")
        set(CPACK_NSIS_MUI_ICON "${WIN_ICON}")
        set(CPACK_NSIS_MUI_UNIICON "${WIN_ICON}")
        # Add uninstall icon (optional, reuses same icon)
        set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\${PROJECT_NAME}.exe")
    endif()

    set(CPACK_NSIS_MODIFY_PATH ON) # Allow adding to PATH
    set(CPACK_PACKAGE_EXECUTABLES "${PROJECT_NAME}" "Sniffy")
    set(CPACK_CREATE_DESKTOP_LINKS "${PROJECT_NAME}")
    set(CPACK_NSIS_MENU_LINKS "bin/${PROJECT_NAME}.exe" "Sniffy") # Add Start Menu shortcut

    # Add Desktop Shortcut (NSIS only)
    set(CPACK_NSIS_EXTRA_INSTALL_COMMANDS "
        CreateShortCut \\\"$DESKTOP\\\\Sniffy.lnk\\\" \\\"$INSTDIR\\\\bin\\\\${PROJECT_NAME}.exe\\\"
    ")
    set(CPACK_NSIS_EXTRA_UNINSTALL_COMMANDS "
        Delete \\\"$DESKTOP\\\\Sniffy.lnk\\\"
    ")

    # --- WiX (MSI) Specific Setup ---
    # Generates a stable GUID for upgrades
    set(CPACK_WIX_UPGRADE_GUID "53896075-B550-4E80-99E7-5324707D822E") 
    set(CPACK_WIX_PRODUCT_ICON "${CMAKE_CURRENT_SOURCE_DIR}/graphics/logo.ico")
    set(CPACK_WIX_PROGRAM_MENU_FOLDER "Sniffy")

elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop")
    set(CPACK_DMG_VOLUME_NAME "Sniffy")
elseif(UNIX)
    set(CPACK_GENERATOR "DEB")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Sniffy Team")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON) # Auto-detect dependencies
endif()

include(CPack)
