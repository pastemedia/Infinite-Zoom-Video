cmake_minimum_required(VERSION 3.22)
project(OmegaZoom VERSION 6.1.0 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
  add_compile_options(/utf-8 /permissive-)
endif()
find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Widgets Svg OpenGLWidgets)
find_package(LibArchive REQUIRED)
find_path(WEBP_INCLUDE_DIR webp/decode.h REQUIRED)
find_library(WEBP_LIBRARY NAMES webp libwebp REQUIRED)
add_library(zoomcore core/automation.cpp core/alignment.cpp core/project.cpp core/camera.cpp core/package.cpp render/cpu.cpp render/video.cpp)
target_include_directories(zoomcore PUBLIC . PRIVATE ${WEBP_INCLUDE_DIR})
target_link_libraries(zoomcore PUBLIC Qt6::Core Qt6::Gui Qt6::Svg PRIVATE ${WEBP_LIBRARY} LibArchive::LibArchive)
add_library(playback STATIC app/device.cpp)
target_include_directories(playback PUBLIC .)
target_link_libraries(playback PRIVATE ${CMAKE_DL_LIBS})
add_executable(omegazoom
  app/main.cpp
  app/canvas.cpp
  app/timeline.cpp
  app/controls.cpp
  app/media_dialogs.cpp
  app/alignreview.cpp
  app/perspective.cpp
  app/flight.cpp
  app/optics.cpp
  app/cinematic.cpp
  app/editor.cpp
  app/editor_ui.cpp
  app/editor_tools.cpp
  app/smoke.cpp
  app/cli.cpp)
target_link_libraries(omegazoom PRIVATE playback zoomcore Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets)
add_custom_command(TARGET omegazoom POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts" "$<TARGET_FILE_DIR:omegazoom>/fonts")
install(DIRECTORY assets/fonts sdk DESTINATION . PATTERN "__pycache__" EXCLUDE)
install(FILES docs/Handbook.html DESTINATION .)
install(TARGETS omegazoom RUNTIME DESTINATION .)
install(DIRECTORY examples DESTINATION . PATTERN "*.py" EXCLUDE)
include(CTest)
if(BUILD_TESTING)
  add_executable(zoomtests tests/core.cpp)
  target_link_libraries(zoomtests PRIVATE playback zoomcore)
  add_test(NAME core COMMAND zoomtests WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
  add_test(NAME validate COMMAND omegazoom validate --project "${CMAKE_CURRENT_SOURCE_DIR}/examples/Five.ozm")
endif()
if(BUILD_TESTING)
  add_test(NAME editor COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Journey.ozm" --smoke-test)
  add_test(NAME demos COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Endless.ozm" --demo-test)
  add_test(NAME scene-search COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Endless.ozm" --search-test)
  add_test(NAME camera-preview COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Endless.ozm" --camera-test)
  set_tests_properties(camera-preview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 30)
  set_tests_properties(scene-search PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
  set_tests_properties(demos PROPERTIES WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 45)
  add_test(NAME alignment COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Canal.ozm" --alignment-test)
  add_test(NAME perspective COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Window.ozm" --perspective-test)
  add_test(NAME registration COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Canal.ozm" --perspective-test)
  add_test(NAME playback COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Canal.ozm" --preview-test)
  add_test(NAME journey COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Canal.ozm" --journey-test)
  add_test(NAME motion COMMAND omegazoom "${CMAKE_CURRENT_SOURCE_DIR}/examples/Window.ozm" --motion-test)
  set_tests_properties(editor alignment perspective registration playback journey motion PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen" TIMEOUT 20)
endif()
