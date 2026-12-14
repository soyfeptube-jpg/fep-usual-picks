cmake_minimum_required(VERSION 3.22)

# Mac: universal binaries (Apple Silicon + Intel). Must be set before project().
set(CMAKE_OSX_ARCHITECTURES "arm64;x86_64" CACHE STRING "")
set(CMAKE_OSX_DEPLOYMENT_TARGET "10.13" CACHE STRING "")

project(FUP VERSION 1.0.0)

option(FUP_PLUGINS        "Build the 8 plugins"                        ON)
option(FUP_INSTALLER_APP  "Build the FUP Installer app"                ON)
option(FUP_TESTS          "Build the headless test harness (Linux CI)" OFF)
option(FUP_COPY_AFTER_BUILD "Copy plugins to the system folders after building" OFF)

include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.6
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_binary_data(FupBinary
    NAMESPACE FupBinary
    HEADER_NAME FupBinary.h
    SOURCES
        shared/fonts/Archivo-ExtraBold.ttf
        shared/fonts/Archivo-SemiBold.ttf
        shared/fonts/JetBrainsMono-Bold.ttf)
set_target_properties(FupBinary PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(FUP_SHARED_SOURCES
    ${CMAKE_CURRENT_SOURCE_DIR}/shared/FupProcessor.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/shared/FupEditor.cpp)

set(FUP_COMMON_DEFS
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    JUCE_REPORT_APP_USAGE=0)

# name | 4-char code | VST3 category | tagline
set(FUP_PLUGINS_TABLE
    "Snap|FuSn|Fx Pitch Shift|pitch correction"
    "Sculpt|FuSc|Fx Pitch Shift|note-by-note pitch editor"
    "Statik|FuSt|Fx Distortion|radio & lo-fi voice"
    "Coro|FuCo|Fx Modulation|choir & crowd maker"
    "Swell|FuSw|Fx Reverb|reverse riser builder"
    "Chop|FuCh|Fx Delay|tempo stutter"
    "Pulse|FuPu|Fx Modulation|tempo LFO modulator"
    "Spacio|FuSp|Fx Reverb|lush reverb")

set(FUP_FORMATS VST3 Standalone)
if(APPLE)
    list(APPEND FUP_FORMATS AU)
endif()
if(DEFINED AAX_SDK_PATH AND EXISTS "${AAX_SDK_PATH}")
    juce_set_aax_sdk_path("${AAX_SDK_PATH}")
    list(APPEND FUP_FORMATS AAX)
endif()

set(FUP_ALL_PLUGIN_SOURCES "")
foreach(row IN LISTS FUP_PLUGINS_TABLE)
    string(REPLACE "|" ";" f "${row}")
    list(GET f 0 NAME)
    if(EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/plugins/${NAME}.cpp)
        list(APPEND FUP_ALL_PLUGIN_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/plugins/${NAME}.cpp)
        string(APPEND FUP_TEST_LIST "X(${NAME})\n")
        string(TOUPPER "${NAME}" UPN)
        list(APPEND FUP_TEST_DEFS FUP_HAS_${UPN})
    endif()
endforeach()

if(FUP_PLUGINS)
    foreach(row IN LISTS FUP_PLUGINS_TABLE)
        string(REPLACE "|" ";" f "${row}")
        list(GET f 0 NAME)
        list(GET f 1 CODE)
        list(GET f 2 CAT)
        list(GET f 3 TAG)
        string(TOLOWER "${NAME}" LOW)
        set(T Fup${NAME})
        juce_add_plugin(${T}
            COMPANY_NAME "Fep"
            COMPANY_WEBSITE "https://fep.ing"
            BUNDLE_ID com.fep.fup.${LOW}
            PLUGIN_MANUFACTURER_CODE Fepx
            PLUGIN_CODE ${CODE}
            FORMATS ${FUP_FORMATS}
            PRODUCT_NAME "FUP ${NAME}"
            DESCRIPTION "FUP ${NAME} - ${TAG} - fep's usual picks"
            VERSION ${PROJECT_VERSION}
            ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons/${LOW}.png"
            IS_SYNTH FALSE
            NEEDS_MIDI_INPUT FALSE
            NEEDS_MIDI_OUTPUT FALSE
            IS_MIDI_EFFECT FALSE
            COPY_PLUGIN_AFTER_BUILD ${FUP_COPY_AFTER_BUILD}
            MICROPHONE_PERMISSION_ENABLED TRUE
            MICROPHONE_PERMISSION_TEXT "The standalone app uses your audio input to process it."
            HARDENED_RUNTIME_ENABLED FALSE
            AU_MAIN_TYPE kAudioUnitType_Effect
            VST3_CATEGORIES ${CAT}
            AAX_CATEGORY AAX_ePlugInCategory_Effect)
        target_sources(${T} PRIVATE
            ${CMAKE_CURRENT_SOURCE_DIR}/plugins/${NAME}.cpp
            ${CMAKE_CURRENT_SOURCE_DIR}/shared/Entry.cpp
            ${FUP_SHARED_SOURCES})
        target_include_directories(${T} PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared)
        target_compile_definitions(${T} PUBLIC ${FUP_COMMON_DEFS} PRIVATE FUP_PLUGIN_FACTORY=create${NAME})
        target_link_libraries(${T}
            PRIVATE juce::juce_audio_utils FupBinary
            PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_lto_flags juce::juce_recommended_warning_flags)
    endforeach()
endif()

if(FUP_INSTALLER_APP)
    add_subdirectory(installer-app)
endif()

if(FUP_TESTS)
    file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/fup_test_list.h "${FUP_TEST_LIST}")
    juce_add_console_app(FupTests PRODUCT_NAME "FupTests")
    target_sources(FupTests PRIVATE tests/main.cpp ${FUP_ALL_PLUGIN_SOURCES} ${FUP_SHARED_SOURCES})
    target_include_directories(FupTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shared ${CMAKE_CURRENT_BINARY_DIR})
    target_compile_definitions(FupTests PRIVATE ${FUP_COMMON_DEFS} ${FUP_TEST_DEFS} JUCE_MODAL_LOOPS_PERMITTED=1)
    target_link_libraries(FupTests PRIVATE juce::juce_audio_utils FupBinary juce::juce_recommended_warning_flags)
endif()
