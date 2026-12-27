cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(SertVokal VERSION 1.0.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
if(MSVC)
  add_compile_options(/utf-8)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(JUCE_DIR "" CACHE PATH "Yerel JUCE klasoru (bos ise indirilir)")
if(JUCE_DIR)
  add_subdirectory(${JUCE_DIR} JUCE)
else()
  include(FetchContent)
  FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
                       GIT_TAG 9.0.7)
  FetchContent_MakeAvailable(JUCE)
endif()

juce_add_plugin(SertVokal
  COMPANY_NAME "SertVokal"
  PLUGIN_MANUFACTURER_CODE Srtv
  PLUGIN_CODE Svk1
  FORMATS VST3
  VST3_CATEGORIES Fx "Pitch Shift"
  PRODUCT_NAME "SertVokal")

target_sources(SertVokal PRIVATE Source/Plugin.cpp)
target_compile_definitions(SertVokal PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0
  JUCE_VST3_CAN_REPLACE_VST2=0 JUCE_DISPLAY_SPLASH_SCREEN=0
  JUCE_USE_XRANDR=0 JUCE_USE_XINERAMA=0 JUCE_USE_XCURSOR=0 JUCE_USE_XINPUT=0)
target_link_libraries(SertVokal PRIVATE juce::juce_audio_processors juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
