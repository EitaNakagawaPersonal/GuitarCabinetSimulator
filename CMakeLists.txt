cmake_minimum_required(VERSION 3.22)
project(SpeakerSim VERSION 0.1.0)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.10 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
if(APPLE)
  set(SPEAKERSIM_FORMATS Standalone VST3 AU)
else()
  set(SPEAKERSIM_FORMATS Standalone VST3)
endif()
juce_add_plugin(SpeakerSim
  PRODUCT_NAME "SpeakerSim"
  PLUGIN_MANUFACTURER_CODE Mine
  PLUGIN_CODE Spk1
  FORMATS ${SPEAKERSIM_FORMATS}
  MICROPHONE_PERMISSION_ENABLED TRUE)
target_sources(SpeakerSim PRIVATE Source/Main.cpp)
target_compile_definitions(SpeakerSim PUBLIC JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0)
target_link_libraries(SpeakerSim
  PRIVATE juce::juce_audio_utils juce::juce_dsp
  PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags)
