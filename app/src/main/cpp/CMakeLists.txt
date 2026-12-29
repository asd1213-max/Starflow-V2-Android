cmake_minimum_required(VERSION 3.22.1)
project(starflow LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(GLUE "${ANDROID_NDK}/sources/android/native_app_glue")
add_library(starflow SHARED main.cpp starflow.cpp
  imgui/imgui.cpp imgui/imgui_draw.cpp imgui/imgui_tables.cpp imgui/imgui_widgets.cpp
  imgui/backends/imgui_impl_android.cpp imgui/backends/imgui_impl_opengl3.cpp
  "${GLUE}/android_native_app_glue.c")
target_include_directories(starflow PRIVATE imgui imgui/backends "${GLUE}")
target_compile_definitions(starflow PRIVATE IMGUI_IMPL_OPENGL_ES3)
target_link_options(starflow PRIVATE -u ANativeActivity_onCreate "-Wl,-z,max-page-size=16384")
target_link_libraries(starflow PRIVATE android EGL GLESv3 log)
