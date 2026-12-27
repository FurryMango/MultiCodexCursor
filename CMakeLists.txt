cmake_minimum_required(VERSION 3.16)
project(MultiCodexCursor LANGUAGES CXX)

function(mcc_target name source)
  add_executable(${name} ${source})
  target_compile_features(${name} PRIVATE cxx_std_17)
  target_include_directories(${name} PRIVATE third_party)
  target_link_libraries(${name} PRIVATE user32 gdi32 gdiplus crypt32 ole32 oleaut32 uuid oleacc dwmapi runtimeobject d3d11 shell32 psapi version advapi32)
  if(MINGW)
    target_link_options(${name} PRIVATE -static)
  endif()
endfunction()

add_library(mcc_mirror STATIC src/mirror_view.cpp src/mirror_surface.cpp)
target_compile_features(mcc_mirror PRIVATE cxx_std_17)
target_link_libraries(mcc_mirror PUBLIC d2d1 dwrite d3d11 dxgi dwmapi ole32 user32)
mcc_target(MultiCodexCursor src/main.cpp)
target_link_libraries(MultiCodexCursor PRIVATE mcc_mirror)
set(asset_dir "${CMAKE_CURRENT_BINARY_DIR}/bin/$<CONFIG>")
set_target_properties(MultiCodexCursor PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${asset_dir}")
add_custom_target(cursor_assets
  COMMAND ${CMAKE_COMMAND} -E make_directory "${asset_dir}"
  COMMAND ${CMAKE_COMMAND} -E copy_if_different
          "${CMAKE_CURRENT_SOURCE_DIR}/bin/cursor.png"
          "${CMAKE_CURRENT_SOURCE_DIR}/bin/cursor.ini"
          "${asset_dir}"
  VERBATIM)
add_dependencies(MultiCodexCursor cursor_assets)
mcc_target(MCCPanel src/panel.cpp)
target_link_libraries(MCCPanel PRIVATE ws2_32)
set_target_properties(MCCPanel PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${asset_dir}")
add_custom_target(panel_assets
  COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/panel" "${asset_dir}/panel")
add_dependencies(MCCPanel panel_assets)

option(BUILD_TESTING "Build native tests and run Windows MCP integration tests" OFF)
if(BUILD_TESTING)
  enable_testing()
  find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
  foreach(test IN ITEMS frame routing document)
    mcc_target(test_${test} tests/test_${test}.cpp)
    # These tests use assert even in Release builds.
    if(MSVC)
      target_compile_options(test_${test} PRIVATE /UNDEBUG)
    else()
      target_compile_options(test_${test} PRIVATE -UNDEBUG)
    endif()
    add_test(NAME ${test} COMMAND test_${test})
  endforeach()
  target_link_libraries(test_frame PRIVATE msimg32 mcc_mirror)
  target_link_libraries(test_document PRIVATE mcc_mirror)
  mcc_target(test_window_fixture tests/window_fixture.cpp)
  add_test(NAME window COMMAND Python3::Interpreter -B
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_window.py" "$<TARGET_FILE:MultiCodexCursor>" "$<TARGET_FILE:test_window_fixture>")
  set_tests_properties(window PROPERTIES RUN_SERIAL TRUE TIMEOUT 50)
  mcc_target(test_control src/main.cpp)
  target_link_libraries(test_control PRIVATE mcc_mirror)
  target_compile_definitions(test_control PRIVATE MCC_TEST_CONTROL)
  add_test(NAME lifecycle COMMAND Python3::Interpreter -B
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lifecycle.py" "$<TARGET_FILE:test_control>")
  set_tests_properties(lifecycle PROPERTIES RUN_SERIAL TRUE TIMEOUT 45)
  foreach(test IN ITEMS mcp multi advanced realtime workspace bridge)
    add_test(NAME ${test} COMMAND Python3::Interpreter -B
      "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_${test}.py" "$<TARGET_FILE:MultiCodexCursor>")
    set_tests_properties(${test} PROPERTIES RUN_SERIAL TRUE TIMEOUT 120)
  endforeach()
  add_test(NAME mirror COMMAND Python3::Interpreter -B
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_mirror.py" "$<TARGET_FILE:MultiCodexCursor>")
  set_tests_properties(mirror PROPERTIES RUN_SERIAL TRUE TIMEOUT 45)
  mcc_target(test_surface tests/test_surface.cpp)
  target_link_libraries(test_surface PRIVATE mcc_mirror)
  add_test(NAME surface COMMAND test_surface)
  set_tests_properties(surface PROPERTIES SKIP_RETURN_CODE 77 TIMEOUT 30)
  get_property(mcc_tests DIRECTORY PROPERTY TESTS)
  foreach(t IN LISTS mcc_tests)
    set_tests_properties(${t} PROPERTIES ENVIRONMENT "MCC_HOME=${CMAKE_CURRENT_BINARY_DIR}/test-state/${t};MCC_NO_PANEL=1")
  endforeach()
endif()

