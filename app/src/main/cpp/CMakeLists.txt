cmake_minimum_required(VERSION 3.22.1)
project(starflow LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(GLUE "${ANDROID_NDK}/sources/android/native_app_glue")

# 上游原样文件集中在 starflow/（绘制核心 + ImGui），我方新增代码分目录：
# platform/（渲染核心与触摸事件）、ui_state/（UiState/事件队列/JSON）、bridge/（JNI 桥）
set(CPP_DIR "${CMAKE_CURRENT_SOURCE_DIR}")
set(UPSTREAM_DIR "${CPP_DIR}/starflow")

add_library(starflow SHARED
  main.cpp
  platform/render_core.cpp
  ui_state/ui_state_json.cpp
  ui_state/fake_ui_state.cpp
  bridge/jni_bridge.cpp
  starflow/starflow.cpp
  starflow/imgui/imgui.cpp
  starflow/imgui/imgui_draw.cpp
  starflow/imgui/imgui_tables.cpp
  starflow/imgui/imgui_widgets.cpp
  starflow/imgui/backends/imgui_impl_android.cpp
  starflow/imgui/backends/imgui_impl_opengl3.cpp
  "${GLUE}/android_native_app_glue.c")
target_include_directories(starflow PRIVATE
  "${CPP_DIR}"
  "${UPSTREAM_DIR}"
  "${UPSTREAM_DIR}/imgui"
  "${UPSTREAM_DIR}/imgui/backends"
  "${GLUE}")
target_compile_definitions(starflow PRIVATE IMGUI_IMPL_OPENGL_ES3)
target_link_options(starflow PRIVATE -u ANativeActivity_onCreate "-Wl,-z,max-page-size=16384")
target_link_libraries(starflow PRIVATE android EGL GLESv3 log)
