cmake_minimum_required(VERSION 3.20)
project(NFSMusicPlayer LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
  message(FATAL_ERROR "Los juegos son de 32 bits: configura con -A Win32")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>") # sin depender del VC Redist

add_library(NFSMusicPlayer SHARED
  src/dllmain.cpp
  src/log.cpp
  src/text.cpp
  src/media/smtc.cpp
  src/media/audio.cpp
  src/config.cpp
  src/library.cpp
  src/director.cpp
  src/games/detect.cpp
  src/games/ug2.cpp
)
target_include_directories(NFSMusicPlayer PRIVATE src)
target_compile_definitions(NFSMusicPlayer PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
target_link_libraries(NFSMusicPlayer PRIVATE version windowsapp ole32)
target_compile_options(NFSMusicPlayer PRIVATE /EHsc /permissive- /utf-8)
set_target_properties(NFSMusicPlayer PROPERTIES SUFFIX ".asi")
