# FUP Installer: one app that installs any of the plugins it carries in its Payload folder.
juce_add_binary_data(FupInstallerData
    NAMESPACE FupInstallerData
    HEADER_NAME FupInstallerData.h
    SOURCES
        ../shared/fonts/Archivo-ExtraBold.ttf
        ../shared/fonts/Archivo-SemiBold.ttf
        ../shared/fonts/JetBrainsMono-Bold.ttf
        ../assets/icons/snap.png
        ../assets/icons/sculpt.png
        ../assets/icons/statik.png
        ../assets/icons/coro.png
        ../assets/icons/swell.png
        ../assets/icons/chop.png
        ../assets/icons/pulse.png
        ../assets/icons/spacio.png)

juce_add_gui_app(FupInstaller
    PRODUCT_NAME "FUP Installer"
    COMPANY_NAME "Fep"
    BUNDLE_ID com.fep.fup.installer
    VERSION ${PROJECT_VERSION}
    ICON_BIG "${CMAKE_CURRENT_SOURCE_DIR}/../assets/icons/fup.png")

target_sources(FupInstaller PRIVATE Main.cpp)
target_compile_definitions(FupInstaller PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
if(MSVC)
    target_compile_options(FupInstaller PRIVATE /utf-8)
    target_link_options(FupInstaller PRIVATE "/MANIFESTUAC:level='requireAdministrator'")   # copying into Program Files needs admin
endif()
target_link_libraries(FupInstaller
    PRIVATE FupInstallerData juce::juce_gui_extra
    PUBLIC juce::juce_recommended_config_flags juce::juce_recommended_warning_flags)
