cmake_minimum_required(VERSION 3.22)
# macOS: must be set before project(); ignored on other systems.
# Universal (Apple Silicon + Intel). For a faster Intel-only build: -DCMAKE_OSX_ARCHITECTURES=x86_64
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
project(Binocular VERSION 1.6.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# JUCE: -DJUCE_DIR=/path/to/JUCE (default: ../juce next to this folder)
set(JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../juce" CACHE PATH "JUCE source folder")
add_subdirectory(${JUCE_DIR} juce EXCLUDE_FROM_ALL)

set(BN_FORMATS VST3)
if(APPLE)
  list(APPEND BN_FORMATS AU)
endif()

# the source files, once for every target (2026-12-23: before, four lists had to be kept the same)
#   BN_MEASURE_SOURCES  the measuring, the spec check and the report: plain C++, no JUCE
#   BN_PLUGIN_SOURCES   the plug-in and its window
set(BN_MEASURE_SOURCES
  src/Analyzer.cpp src/BandAnalyzer.cpp src/DialogDetector.cpp src/HistoryGraph.cpp src/KWeighting.cpp src/LeqM.cpp
  src/LoudnessMeter.cpp src/PdfPage.cpp src/Report.cpp src/ReportPdf.cpp src/Scopes.cpp src/SpecCheck.cpp
  src/Timecode.cpp src/TotalMeter.cpp src/TruePeak.cpp
  third_party/wdl/fft.c)
set(BN_PLUGIN_SOURCES
  src/PluginProcessor.cpp src/PluginEditor.cpp
  src/EditorBands.cpp src/EditorControls.cpp src/EditorFooter.cpp src/EditorHeader.cpp src/EditorInput.cpp
  src/EditorLoudness.cpp src/EditorPanels.cpp src/EditorReport.cpp src/EditorScopes.cpp src/EditorSpecCheck.cpp
  src/EditorStatus.cpp src/EditorWholeMix.cpp src/EditorWidgets.cpp
  src/AfterglowTrace.cpp src/Look.cpp src/Verdict.cpp
  src/ErrorLog.cpp src/UpdateCheck.cpp)

juce_add_plugin(Binocular
  COMPANY_NAME "dmajorsound"
  COMPANY_WEBSITE "https://dmajorsound.com"
  PLUGIN_MANUFACTURER_CODE Dmjs
  PLUGIN_CODE Bnoc
  FORMATS ${BN_FORMATS}
  PRODUCT_NAME "Binocular"
  VERSION 1.6.0
  IS_SYNTH FALSE
  NEEDS_MIDI_INPUT FALSE
  NEEDS_MIDI_OUTPUT FALSE
  IS_MIDI_EFFECT FALSE
  EDITOR_WANTS_KEYBOARD_FOCUS TRUE
  VST3_CATEGORIES Fx Analyzer
  AU_MAIN_TYPE kAudioUnitType_Effect
  COPY_PLUGIN_AFTER_BUILD FALSE)

target_sources(Binocular PRIVATE ${BN_PLUGIN_SOURCES} ${BN_MEASURE_SOURCES})
target_include_directories(Binocular PRIVATE src third_party/wdl)

target_compile_definitions(Binocular PUBLIC
  WDL_FFT_REALSIZE=8
  JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0
  JUCE_DISPLAY_SPLASH_SCREEN=0)
option(BN_MINIMAL_X11 "Linux: build without the Xrandr/Xinerama/Xcursor/XInput2/Xrender dev headers" OFF)
if(UNIX AND NOT APPLE AND BN_MINIMAL_X11)
  target_compile_definitions(Binocular PUBLIC JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0
                                                JUCE_USE_XINPUT=0 JUCE_USE_XRENDER=0)
endif()

# the plug-in's typefaces (SIL Open Font License, see fonts/): Atkinson Hyperlegible Next for text,
# Atkinson Hyperlegible Mono for numbers (2026-12-19, Bernd's choice; before: Mulish and Red Hat Mono)
juce_add_binary_data(BinocularFonts SOURCES
  fonts/AtkinsonHyperlegibleNext-Regular.ttf fonts/AtkinsonHyperlegibleNext-SemiBold.ttf
  fonts/AtkinsonHyperlegibleNext-Bold.ttf fonts/AtkinsonHyperlegibleMono-Medium.ttf
  fonts/AtkinsonHyperlegibleMono-SemiBold.ttf)
set_target_properties(BinocularFonts PROPERTIES POSITION_INDEPENDENT_CODE ON)

target_link_libraries(Binocular PRIVATE BinocularFonts
  juce::juce_audio_processors juce::juce_gui_basics
  PUBLIC juce::juce_recommended_config_flags)

# CLAP (via clap-juce-extensions, fetched next to JUCE; skipped if missing)
set(CLAP_JUCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../clap-juce-extensions" CACHE PATH "clap-juce-extensions checkout")
if(EXISTS "${CLAP_JUCE_DIR}/CMakeLists.txt")
  add_subdirectory(${CLAP_JUCE_DIR} clap-juce EXCLUDE_FROM_ALL)
  clap_juce_extensions_plugin(TARGET Binocular
    CLAP_ID "com.dmajorsound.binocular"
    CLAP_FEATURES audio-effect analyzer stereo)
endif()

# self-test of the update download (run by the GitHub build before anything is released)
option(BN_UPDATE_TEST "Build the update download self-test" OFF)
if(BN_UPDATE_TEST)
  juce_add_console_app(BinocularUpdateTest)
  target_sources(BinocularUpdateTest PRIVATE tests/update_download.cpp src/UpdateCheck.cpp src/ErrorLog.cpp)
  target_compile_definitions(BinocularUpdateTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
  target_link_libraries(BinocularUpdateTest PRIVATE juce::juce_core juce::juce_data_structures juce::juce_events
                        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# self-test of the speaker maps (which layouts are 5.1 / 7.1, where each speaker lands); 2026-12-16 with 7.1 support
option(BN_LAYOUT_TEST "Build the channel layout self-test" OFF)
if(BN_LAYOUT_TEST)
  juce_add_console_app(BinocularLayoutTest)
  target_sources(BinocularLayoutTest PRIVATE tests/layout.cpp)
  target_include_directories(BinocularLayoutTest PRIVATE src)
  target_compile_definitions(BinocularLayoutTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
  target_link_libraries(BinocularLayoutTest PRIVATE juce::juce_core juce::juce_audio_basics
                        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# the measuring itself, no JUCE needed (2026-12-16: before, these were only run by hand):
#   BinocularEbuCheck     the loudness meter against the EBU test cases (Tech 3341 / 3342), plus 5.1 and 7.1
#   BinocularDialogCheck  the dialog detector on synthetic speech, music and noise (tests/dialogcheck.cpp)
#   BinocularReportCheck  spec check, outliers, report (PDF / CSV) and Leq(m) against ISO 21727 (tests/reportcheck.cpp)
option(BN_MEASURE_TEST "Build the loudness and dialog self-tests" OFF)
if(BN_MEASURE_TEST)
  foreach(t EbuCheck DialogCheck ReportCheck)
    string(TOLOWER ${t} src)
    add_executable(Binocular${t} tests/${src}.cpp ${BN_MEASURE_SOURCES})
    target_include_directories(Binocular${t} PRIVATE src third_party/wdl)
    target_compile_definitions(Binocular${t} PRIVATE WDL_FFT_REALSIZE=8 _USE_MATH_DEFINES)
  endforeach()
endif()

# self-test of the error log (crash notes, repeats, export without home paths, the support mail)
option(BN_LOG_TEST "Build the error log self-test" OFF)
if(BN_LOG_TEST)
  juce_add_console_app(BinocularLogTest)
  target_sources(BinocularLogTest PRIVATE tests/errorlog.cpp src/ErrorLog.cpp)
  target_include_directories(BinocularLogTest PRIVATE src)
  target_compile_definitions(BinocularLogTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_STANDALONE_APPLICATION=1)
  target_link_libraries(BinocularLogTest PRIVATE juce::juce_core
                        PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
endif()

# pictures of the window without a DAW (tools/screenshots.cpp): every page, look and size as PNG files
# 2026-12-16 (Bernd's rule: a picture before every push): renders the real editor code, so the pictures show exactly
# what the plug-in draws. Not built by the release workflow.
option(BN_SHOTS "Build the screenshot tool" OFF)
if(BN_SHOTS)
  juce_add_gui_app(BinocularShots PRODUCT_NAME "BinocularShots")
  target_sources(BinocularShots PRIVATE tools/screenshots.cpp ${BN_PLUGIN_SOURCES} ${BN_MEASURE_SOURCES})
  target_include_directories(BinocularShots PRIVATE src third_party/wdl)
  target_compile_definitions(BinocularShots PRIVATE WDL_FFT_REALSIZE=8 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
    JUCE_STANDALONE_APPLICATION=1 JucePlugin_Name="Binocular" JucePlugin_VersionString="${PROJECT_VERSION}"
    JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0 JUCE_USE_XRENDER=0)
  target_link_libraries(BinocularShots PRIVATE BinocularFonts juce::juce_audio_processors juce::juce_gui_basics
    PUBLIC juce::juce_recommended_config_flags)
endif()
