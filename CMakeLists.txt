cmake_minimum_required(VERSION 3.20)
project(AisenX LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOMOC ON)

# Dependency root. The SDKs are not included in this repository; see README.md.
# Layout: <deps>/QT/6.8.3/mingw_64_static, <deps>/opencv_install, <deps>/onnxruntime
set(AISENX_DEPS_DIR "${CMAKE_SOURCE_DIR}" CACHE PATH "Directory that contains the Qt, OpenCV and ONNX Runtime SDKs")
file(TO_CMAKE_PATH "${AISENX_DEPS_DIR}" AISENX_DEPS_DIR)

# Qt 6.8.3 paths — force static libraries
list(PREPEND CMAKE_PREFIX_PATH "${AISENX_DEPS_DIR}/QT/6.8.3/mingw_64_static")
set(Qt6_DIR "${AISENX_DEPS_DIR}/QT/6.8.3/mingw_64_static/lib/cmake/Qt6")
set(QT_DEFAULT_LIB_TYPE STATIC)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent Network)

qt_standard_project_setup()

# ============================================================
# Core engine source files (shared between ImGui and Qt)
# ============================================================
set(CORE_SOURCES
    src/core/script_engine.cpp
    src/core/hooks.cpp
    src/core/updater.cpp
    src/core/recorder.cpp
    src/core/config.cpp
    src/core/input_sim.cpp
    src/core/features.cpp
    src/core/stm32_io.cpp
    src/core/image_match.cpp
    src/core/yolo_detect.cpp
    src/core/audio_detect.cpp
    src/core/aes_crypto.cpp
    src/core/version.cpp
    src/core/sift_tracker.cpp
    src/core/auto_run_map.cpp
    src/core/map_position_tracker.cpp
    src/core/route_executor.cpp
    src/core/minimap_detector.cpp
    src/core/arrow_tracker.cpp
    src/core/loftr_positioner.cpp
    src/core/mining_engine.cpp
    libs/miniz.cpp
    libs/miniz_tdef.cpp
    libs/miniz_tinfl.cpp
    libs/miniz_zip.cpp
)

# ============================================================
# Qt UI source files
# ============================================================
set(QT_UI_SOURCES
    src/qt/main_qt.cpp
    src/qt/MainWindow.cpp
    src/qt/MainWindow.h
    src/qt/SidebarWidget.cpp
    src/qt/SidebarWidget.h
    src/qt/PageContainer.cpp
    src/qt/PageContainer.h
    src/qt/PageWidget.h
    src/qt/AppBridge.h
    src/qt/widgets/FeaturePanelWidget.cpp
    src/qt/widgets/FeaturePanelWidget.h
    src/qt/widgets/HotkeyCaptureButton.cpp
    src/qt/widgets/HotkeyCaptureButton.h
    src/qt/widgets/ToggleSwitch.cpp
    src/qt/widgets/ToggleSwitch.h
    src/qt/widgets/DelaySliderWidget.cpp
    src/qt/widgets/DelaySliderWidget.h
    src/qt/widgets/NoWheelSlider.h
    src/qt/widgets/CustomSpinBox.cpp
    src/qt/widgets/CustomSpinBox.h
    src/qt/widgets/ScriptCardWidget.cpp
    src/qt/widgets/ScriptCardWidget.h
    src/qt/widgets/ScriptCodeEditor.cpp
    src/qt/widgets/ScriptCodeEditor.h
    src/qt/widgets/MapCanvas.cpp
    src/qt/widgets/MapCanvas.h
    src/qt/pages/HomePage.cpp
    src/qt/pages/HomePage.h
    src/qt/pages/ConfigPage.cpp
    src/qt/pages/ConfigPage.h
    src/qt/pages/AutomationPage.cpp
    src/qt/pages/AutomationPage.h
    src/qt/pages/AutoRunMapPage.cpp
    src/qt/pages/AutoRunMapPage.h
    src/qt/pages/ScriptPage.cpp
    src/qt/pages/ScriptPage.h
    src/qt/pages/SettingsPage.cpp
    src/qt/pages/SettingsPage.h
    src/qt/ActionEditorWindow.cpp
    src/qt/ActionEditorWindow.h
    src/qt/OverlayWidget.cpp
    src/qt/OverlayWidget.h
    src/qt/RecordOverlayWidget.cpp
    src/qt/RecordOverlayWidget.h
    src/qt/RunningOverlayWidget.cpp
    src/qt/RunningOverlayWidget.h
    src/qt/CoordPickOverlay.cpp
    src/qt/CoordPickOverlay.h
    src/qt/TrayIcon.cpp
    src/qt/TrayIcon.h
    src/qt/DialogManager.cpp
    src/qt/DialogManager.h
    src/qt/UpdateDialog.cpp
    src/qt/UpdateDialog.h
    src/qt/HardwareCheckDialog.cpp
    src/qt/HardwareCheckDialog.h
    src/qt/HookBridge.cpp
    src/qt/HookBridge.h
    src/qt/qt_stubs.cpp
    src/qt/globals_def.cpp
)

# ============================================================
# Qt Resources
# ============================================================
set(QT_RESOURCES
    resources.qrc
)

# ============================================================
# Windows Resource (icon + version info)
# ============================================================
set(WIN_RESOURCES
    qt_app.rc
)
# windres needs source dir to find icon.ico referenced in .rc
set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} --include-dir=${CMAKE_SOURCE_DIR} --preprocessor-arg=-finput-charset=UTF-8")

# ============================================================
# Executable
# ============================================================
qt_add_executable(AisenX
    ${CORE_SOURCES}
    ${QT_UI_SOURCES}
    ${QT_RESOURCES}
    ${WIN_RESOURCES}
)

# ============================================================
# Compile definitions
# ============================================================
target_compile_definitions(AisenX PRIVATE AISENX_QT_BUILD QT_STATICPLUGIN)

# ============================================================
# Include paths
# ============================================================
target_include_directories(AisenX PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_SOURCE_DIR}/src/core
    ${CMAKE_SOURCE_DIR}/src/include
    ${CMAKE_SOURCE_DIR}/src/qt
    ${CMAKE_SOURCE_DIR}/src/qt/widgets
    ${CMAKE_SOURCE_DIR}/src/qt/pages
    ${AISENX_DEPS_DIR}/onnxruntime/include
    ${CMAKE_SOURCE_DIR}/libs/minimp3
    ${CMAKE_SOURCE_DIR}/libs/stb_vorbis
    ${CMAKE_SOURCE_DIR}/libs
    ${AISENX_DEPS_DIR}/opencv_install/include
)

# ============================================================
# Link libraries
# ============================================================

# OpenCV static libs
target_link_directories(AisenX PRIVATE
    ${AISENX_DEPS_DIR}/opencv_install/x64/mingw/staticlib
)
target_link_libraries(AisenX PRIVATE
    opencv_features2d4100
    opencv_calib3d4100
    opencv_flann4100
    opencv_imgproc4100
    opencv_core4100
    zlib
)

# ONNX Runtime (动态加载，不静态链接)
# target_link_libraries(AisenX PRIVATE
#     ${CMAKE_SOURCE_DIR}/onnxruntime/lib/libonnxruntime.a
# )

# Qt — static libraries
target_link_libraries(AisenX PRIVATE Qt6::Widgets Qt6::Concurrent Qt6::Network gdiplus)

# Qt static plugins — use CMake-native qt_import_plugins
qt_import_plugins(AisenX
    INCLUDE Qt6::QWindowsIntegrationPlugin
    INCLUDE Qt6::QJpegPlugin
    INCLUDE Qt6::QGifPlugin
    INCLUDE Qt6::QICOPlugin
)

# Win32 system libraries
target_link_libraries(AisenX PRIVATE
    opengl32 user32 shell32 gdi32 dwmapi shlwapi
    wininet ole32 oleaut32 wbemuuid setupapi
    iphlpapi winmm imm32
    hid
)

# HID library (link against MinGW's bundled libhid.a)
target_link_libraries(AisenX PRIVATE
    hid
    -Wl,--allow-multiple-definition
)

# ============================================================
# Compiler flags
# ============================================================
target_compile_options(AisenX PRIVATE -O2 -Wall -Wextra -Wno-missing-field-initializers)
target_link_options(AisenX PRIVATE -static -static-libgcc -static-libstdc++ -mwindows -Wl,--allow-multiple-definition)

# ============================================================
# Windows subsystem (hide console)
# ============================================================
set_target_properties(AisenX PROPERTIES
    WIN32_EXECUTABLE TRUE
)

# No windeployqt needed — Qt is statically linked
