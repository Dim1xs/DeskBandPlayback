cmake_minimum_required(VERSION 3.20)
cmake_policy(SET CMP0091 NEW)

project(DeskBandPlayback LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SOURCES
    src/AudioVolume.cpp
    src/ClassFactory.cpp
    src/DeskBand.cpp
    src/DllMain.cpp
    src/Flyout.cpp
    src/MediaSession.cpp
    src/Renderer.cpp
    src/Settings.cpp
    src/SettingsDialog.cpp
)

set(HEADERS
    src/AudioVolume.h
    src/ClassFactory.h
    src/DeskBand.h
    src/Flyout.h
    src/MediaSession.h
    src/Renderer.h
    src/Settings.h
    src/SettingsDialog.h
)

set(CPPWINRT_INCLUDE_DIR "" CACHE PATH "Path to the SDK cppwinrt include folder")

if(NOT CPPWINRT_INCLUDE_DIR AND CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION)
    set(_cppwinrt_candidate
        "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/Include/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/cppwinrt")
    if(EXISTS "${_cppwinrt_candidate}/winrt/Windows.Foundation.h")
        set(CPPWINRT_INCLUDE_DIR "${_cppwinrt_candidate}")
    endif()
endif()

if(NOT CPPWINRT_INCLUDE_DIR)
    file(GLOB _cppwinrt_versions
        "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/Include/*/cppwinrt"
        "C:/Program Files (x86)/Windows Kits/10/Include/*/cppwinrt")
    list(SORT _cppwinrt_versions)
    list(REVERSE _cppwinrt_versions)
    foreach(_candidate IN LISTS _cppwinrt_versions)
        if(EXISTS "${_candidate}/winrt/Windows.Foundation.h")
            set(CPPWINRT_INCLUDE_DIR "${_candidate}")
            break()
        endif()
    endforeach()
endif()

if(NOT CPPWINRT_INCLUDE_DIR)
    message(FATAL_ERROR "C++/WinRT headers not found. Install the Windows 10/11 SDK "
                        "or pass -DCPPWINRT_INCLUDE_DIR=<sdk>/Include/<ver>/cppwinrt")
endif()

message(STATUS "Using C++/WinRT headers from ${CPPWINRT_INCLUDE_DIR}")

set(DEF_FILE ${CMAKE_CURRENT_SOURCE_DIR}/src/DeskBandPlayback.def)

add_library(${PROJECT_NAME} SHARED ${SOURCES} ${HEADERS})

target_include_directories(${PROJECT_NAME} PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)

target_include_directories(${PROJECT_NAME} SYSTEM PRIVATE
    ${CPPWINRT_INCLUDE_DIR}
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    WIN32
    _WINDOWS
    _USRDLL
    DESKBANDPLAYBACK_EXPORTS
    UNICODE
    _UNICODE
    NOMINMAX
    WINVER=0x0A00
    _WIN32_WINNT=0x0A00
)

target_compile_definitions(${PROJECT_NAME} PRIVATE
    $<$<CONFIG:Debug>:_DEBUG>
    $<$<NOT:$<CONFIG:Debug>>:NDEBUG>
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL"
)

target_compile_options(${PROJECT_NAME} PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:
        /W4
        /WX
        /external:anglebrackets
        /external:W0
        $<$<CONFIG:Debug>:/Od>
        $<$<NOT:$<CONFIG:Debug>>:/O2 /GL>
        /Zi
        /MP
    >
    $<$<AND:$<CXX_COMPILER_ID:MSVC>,$<CONFIG:Debug>>:/RTC1>
)

target_link_options(${PROJECT_NAME} PRIVATE
    $<$<CXX_COMPILER_ID:MSVC>:
        /SUBSYSTEM:WINDOWS
        /DYNAMICBASE:NO
        /NXCOMPAT:NO
        "/DEF:${DEF_FILE}"
        $<$<CONFIG:Debug>:/INCREMENTAL /DEBUG:FULL>
        $<$<NOT:$<CONFIG:Debug>>:/INCREMENTAL:NO /LTCG /OPT:REF /OPT:ICF>
    >
)

target_link_libraries(${PROJECT_NAME} PRIVATE
    uxtheme
    strsafe
    gdi32
    advapi32
    gdiplus
    shlwapi
    ole32
    comdlg32
    windowsapp
    shell32
    mmdevapi
)

set_target_properties(${PROJECT_NAME} PROPERTIES
    OUTPUT_NAME "DeskBandPlayback"
    PREFIX ""
    DEBUG_POSTFIX ""
)