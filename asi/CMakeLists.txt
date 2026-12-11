cmake_minimum_required(VERSION 3.24)
project(NFSMusicPlayer LANGUAGES C CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Los juegos son de 32 bits: configura con -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # sin depender del VC Redist

include(FetchContent)
FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui GIT_TAG v1.91.9b GIT_SHALLOW TRUE)
FetchContent_Declare(minhook GIT_REPOSITORY https://github.com/TsudaKageyu/minhook
                     GIT_TAG 6c159f4e551edaff1bc00b4dd267fa53bfabca74)
FetchContent_Declare(json URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
                     URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d)
FetchContent_Populate(imgui)    # solo se descargan las fuentes; se compilan aquí abajo
FetchContent_Populate(minhook)
FetchContent_Populate(json)

add_library(NFSMusicPlayer SHARED
  src/dllmain.cpp
  src/log.cpp
  src/text.cpp
  src/config.cpp
  src/library.cpp
  src/director.cpp
  src/scanner.cpp
  src/media/smtc.cpp
  src/media/audio.cpp
  src/media/browser.cpp
  src/games/detect.cpp
  src/games/ug2.cpp
  src/games/ug2_menu.cpp
  src/overlay/overlay.cpp
  src/overlay/d3d9_hook.cpp
  # Dear ImGui (MIT)
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_dx9.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
  # MinHook (BSD-2)
  ${minhook_SOURCE_DIR}/src/buffer.c
  ${minhook_SOURCE_DIR}/src/hook.c
  ${minhook_SOURCE_DIR}/src/trampoline.c
  ${minhook_SOURCE_DIR}/src/hde/hde32.c
)
target_include_directories(NFSMusicPlayer PRIVATE src ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends
                           ${minhook_SOURCE_DIR}/include ${json_SOURCE_DIR}/single_include)
target_compile_definitions(NFSMusicPlayer PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(NFSMusicPlayer PRIVATE version windowsapp ole32 d3d9 ws2_32 bcrypt)
target_compile_options(NFSMusicPlayer PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHsc /permissive- /utf-8>)
set_target_properties(NFSMusicPlayer PROPERTIES SUFFIX ".asi")
