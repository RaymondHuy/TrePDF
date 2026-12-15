# Only the SDK headers, import library and loader are used. Edge supplies the engine.
include(FetchContent)
if(POLICY CMP0135)
    cmake_policy(SET CMP0135 NEW)
endif()
set(_webview2_version 1.0.3650.58)
set(_webview2_package "microsoft.web.webview2.${_webview2_version}.nupkg")
set(_webview2_url "https://api.nuget.org/v3-flatcontainer/microsoft.web.webview2/${_webview2_version}/${_webview2_package}")
if(EXISTS "${PROJECT_SOURCE_DIR}/_deps/windows/downloads/${_webview2_package}")
    set(_webview2_url "${PROJECT_SOURCE_DIR}/_deps/windows/downloads/${_webview2_package}")
endif()
FetchContent_Declare(webview2 URL "${_webview2_url}"
    URL_HASH SHA256=911a472128c82ac8baa0c486c23342cc9dd6e7dc50d754e676726642ca065c60)
FetchContent_MakeAvailable(webview2)
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
    set(_webview2_arch arm64)
elseif(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(_webview2_arch x64)
else()
    set(_webview2_arch x86)
endif()
set(_webview2_native "${webview2_SOURCE_DIR}/build/native")
add_library(WebView2::Loader SHARED IMPORTED)
set_target_properties(WebView2::Loader PROPERTIES
    INTERFACE_INCLUDE_DIRECTORIES "${_webview2_native}/include"
    IMPORTED_IMPLIB "${_webview2_native}/${_webview2_arch}/WebView2Loader.dll.lib"
    IMPORTED_LOCATION "${_webview2_native}/${_webview2_arch}/WebView2Loader.dll")

function(trepdf_copy_webview_loader target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:WebView2::Loader>"
            "$<TARGET_FILE_DIR:${target}>" VERBATIM)
endfunction()
