cmake_minimum_required(VERSION 3.16)
project(audio-visualizer VERSION 0.4.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Raspberry Pi: cmake -B build -DOPENGL_VERSION="ES 3.0"
set(CUSTOMIZE_BUILD ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RAUDIO OFF CACHE BOOL "" FORCE)   # we use miniaudio directly
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
add_subdirectory(third_party/raylib EXCLUDE_FROM_ALL)
find_package(Threads REQUIRED)
if(MINGW)
  add_link_options(-static)   # one .exe with no extra DLLs
endif()

# Analysis alone: no window, no sound card.
add_library(av_analysis STATIC src/analyzer.cpp)
target_include_directories(av_analysis PUBLIC src)

add_library(av_audio STATIC src/audio_engine.cpp)
target_include_directories(av_audio PUBLIC src PRIVATE third_party/miniaudio)
target_link_libraries(av_audio PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(NOT WIN32)
  target_link_libraries(av_audio PUBLIC m)
endif()

add_library(av_views STATIC src/views.cpp)
target_link_libraries(av_views PUBLIC av_analysis raylib)

add_library(av_visuals STATIC visuals/glass_skyline.cpp visuals/inkwhirl.cpp visuals/echo_tunnel.cpp)
target_include_directories(av_visuals PUBLIC visuals)
target_link_libraries(av_visuals PUBLIC av_views)

add_library(av_skin STATIC skin/player_skin.cpp skin/file_dialog.cpp)
target_include_directories(av_skin PUBLIC skin)
target_link_libraries(av_skin PUBLIC av_audio av_views)
if(WIN32)
  target_link_libraries(av_skin PUBLIC comdlg32)
endif()

# The player. src/main.cpp is still there as a plain test window (target av_plain).
add_executable(audio-visualizer skin/main.cpp src/platform.cpp)
target_link_libraries(audio-visualizer PRIVATE av_skin av_visuals)
add_executable(av_plain EXCLUDE_FROM_ALL src/main.cpp src/platform.cpp)
target_link_libraries(av_plain PRIVATE av_audio av_views av_visuals)
if(WIN32)
  target_link_libraries(audio-visualizer PRIVATE comdlg32 shell32 ole32)
  target_link_libraries(av_plain PRIVATE comdlg32 shell32 ole32)
  set_target_properties(audio-visualizer PROPERTIES WIN32_EXECUTABLE ON)
elseif(NOT APPLE)
  target_link_options(audio-visualizer PRIVATE -static-libstdc++ -static-libgcc)
endif()

enable_testing()
add_executable(av_tests tests/tests.cpp)
target_link_libraries(av_tests PRIVATE av_audio av_analysis)
add_test(NAME av_tests COMMAND av_tests)
