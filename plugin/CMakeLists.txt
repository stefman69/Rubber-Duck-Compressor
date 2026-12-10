cmake_minimum_required(VERSION 3.18)
project(RubberDuck VERSION 0.1.93 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(MB4_PLUGIN "Build iPlug2 VST3" OFF)
enable_testing()
add_executable(mb4_tests Tests/test.cpp)
add_test(NAME mb4_dsp COMMAND mb4_tests)
find_package(Threads REQUIRED)
add_executable(mb4_telemetry_tests Tests/telemetry.cpp)
target_link_libraries(mb4_telemetry_tests PRIVATE Threads::Threads)
add_test(NAME mb4_telemetry COMMAND mb4_telemetry_tests)
add_executable(mb4_learn_tests Tests/learn.cpp)
target_link_libraries(mb4_learn_tests PRIVATE Threads::Threads)
add_test(NAME mb4_learn COMMAND mb4_learn_tests)
add_executable(mb4_r006_tests Tests/r006.cpp)
add_test(NAME mb4_r006 COMMAND mb4_r006_tests)
add_executable(mb4_ui_contract_tests Tests/ui_contract.cpp)
add_test(NAME mb4_ui_contract COMMAND mb4_ui_contract_tests)
add_test(NAME mb4_r090_automation_matrix COMMAND mb4_ui_contract_tests --automation-matrix)
# Sustained harmonic input: all eleven styles must produce actual intensity
# separation after editor application, not merely different knobs.
foreach(style RANGE 0 10)
  add_test(NAME mb4_r092_strings_${style} COMMAND mb4_ui_contract_tests --strength-strings ${style})
endforeach()
foreach(style 2 4 10)
  add_test(NAME mb4_r092_quiet_strings_${style} COMMAND mb4_ui_contract_tests --strength-strings ${style} 0.125)
endforeach()
add_executable(mb4_focus_tests Tests/focus.cpp)
add_test(NAME mb4_focus COMMAND mb4_focus_tests)
add_executable(mb4_r009_tests Tests/r009.cpp)
add_test(NAME mb4_r009 COMMAND mb4_r009_tests)
add_executable(mb4_auto_tests Tests/auto.cpp)
add_test(NAME mb4_auto COMMAND mb4_auto_tests)
add_executable(mb4_r013_tests Tests/r013.cpp)
add_test(NAME mb4_r013 COMMAND mb4_r013_tests)
add_executable(mb4_brand_tests Tests/branding.cpp)
add_test(NAME mb4_brand COMMAND mb4_brand_tests)
add_executable(mb4_r019_tests Tests/r019.cpp)
add_test(NAME mb4_r019 COMMAND mb4_r019_tests)
if(MB4_PLUGIN)
  # Normalize native separators before including iPlug2.
  file(TO_CMAKE_PATH "${IPLUG2_DIR}" IPLUG2_DIR)
  if(NOT EXISTS "${IPLUG2_DIR}/iPlug2.cmake")
    message(FATAL_ERROR "Set IPLUG2_DIR to a current iPlug2 checkout")
  endif()
  set(IPLUG_DEPLOY_PLUGINS OFF CACHE BOOL "Stage and validate before deployment" FORCE)
  if(WIN32)
    enable_language(RC)
  endif()
  include("${IPLUG2_DIR}/iPlug2.cmake")
  find_package(iPlug2 REQUIRED)
  iplug_add_plugin(${PROJECT_NAME} SOURCES MB4Dynamics.cpp MB4Dynamics.h DSP/Engine.h DSP/Spectral.h DSP/Telemetry.h DSP/Channels.h DSP/Learn.h DSP/AutoLearn.h UI/Editor.h UI/Branding.h UI/DuckAsset.h UI/BathArt.h resources/resource.h RESOURCES resources/fonts/Roboto-Regular.ttf resources/images/duck.png resources/images/bath-tiles.png resources/images/soap-bubble.png FORMATS VST3)
  if(WIN32)
    # The final PE resource table is registered and verified by BUILD.py.
    add_executable(rubber_duck_native_check Tools/NativeCheck.cpp)
    target_include_directories(rubber_duck_native_check PRIVATE "${IPLUG2_DIR}/Dependencies/IPlug/VST3_SDK")
    target_link_libraries(rubber_duck_native_check PRIVATE user32 ole32)
  endif()
endif()
add_executable(mb4_flat_focus_tests Tests/flat_focus.cpp)
add_test(NAME mb4_flat_focus COMMAND mb4_flat_focus_tests)
add_executable(mb4_rounded_focus_tests Tests/rounded_focus.cpp)
add_test(NAME mb4_rounded_focus COMMAND mb4_rounded_focus_tests)
add_executable(mb4_r021_tests Tests/r021.cpp)
add_test(NAME mb4_r021 COMMAND mb4_r021_tests)
add_executable(mb4_r022_tests Tests/r022.cpp)
add_test(NAME mb4_r022 COMMAND mb4_r022_tests)

add_executable(mb4_r023_tests Tests/r023.cpp)
add_test(NAME mb4_r023 COMMAND mb4_r023_tests)

add_executable(mb4_r025_tests Tests/r025.cpp)
add_test(NAME mb4_r025 COMMAND mb4_r025_tests)

add_executable(mb4_r027_tests Tests/r027.cpp)
add_test(NAME mb4_r027 COMMAND mb4_r027_tests)

add_executable(mb4_r028_tests Tests/r028.cpp)
add_test(NAME mb4_r028 COMMAND mb4_r028_tests)

add_executable(mb4_r029_tests Tests/r029.cpp)
add_test(NAME mb4_r029 COMMAND mb4_r029_tests)

add_executable(mb4_r030_tests Tests/r030.cpp)
add_test(NAME mb4_r030 COMMAND mb4_r030_tests)

add_executable(mb4_r031_tests Tests/r031.cpp)
add_test(NAME mb4_r031 COMMAND mb4_r031_tests)

add_executable(mb4_r032_tests Tests/r032.cpp)
add_test(NAME mb4_r032 COMMAND mb4_r032_tests)

add_executable(mb4_r033_tests Tests/r033.cpp)
add_test(NAME mb4_r033 COMMAND mb4_r033_tests)

add_executable(mb4_r034_tests Tests/r034.cpp)
add_test(NAME mb4_r034 COMMAND mb4_r034_tests)

add_executable(mb4_r035_tests Tests/r035.cpp)
add_test(NAME mb4_r035 COMMAND mb4_r035_tests)

add_executable(mb4_r036_tests Tests/r036.cpp)
add_test(NAME mb4_r036 COMMAND mb4_r036_tests)

add_executable(mb4_r037_tests Tests/r037.cpp)
add_test(NAME mb4_r037 COMMAND mb4_r037_tests)

add_executable(mb4_r038_tests Tests/r038.cpp)
add_test(NAME mb4_r038 COMMAND mb4_r038_tests)

add_executable(mb4_r039_tests Tests/r039.cpp)
foreach(rate 44100 48000 96000 192000)
  add_test(NAME mb4_r039_${rate} COMMAND mb4_r039_tests ${rate})
endforeach()
add_executable(mb4_r039_safety_tests Tests/r039_safety.cpp)
add_test(NAME mb4_r039_safety COMMAND mb4_r039_safety_tests)

add_executable(mb4_r040_tests Tests/r040.cpp)
foreach(role 0 1 2 3 4 8)
  add_test(NAME mb4_r040_role_${role} COMMAND mb4_r040_tests ${role})
endforeach()
add_test(NAME mb4_r040_mixed COMMAND mb4_r040_tests mixed)

add_executable(mb4_r041_tests Tests/r041.cpp Tests/R041ReferenceProbe.h)
foreach(rate 44100 48000 96000 192000)
  add_test(NAME mb4_r041_${rate} COMMAND mb4_r041_tests ${rate})
endforeach()

add_executable(mb4_r043_tests Tests/r043.cpp DSP/StateMigration.h)
add_test(NAME mb4_r043 COMMAND mb4_r043_tests)
add_executable(mb4_r044_tests Tests/r044.cpp)
target_link_libraries(mb4_r044_tests PRIVATE Threads::Threads)
add_test(NAME mb4_r044 COMMAND mb4_r044_tests)
add_executable(mb4_r045_tests Tests/r045.cpp)
foreach(rate 44100 48000 96000 192000)
  add_test(NAME mb4_r045_${rate} COMMAND mb4_r045_tests ${rate})
endforeach()

add_executable(mb4_r049_tests Tests/r049.cpp)
foreach(rate 44100 48000 96000 192000)
  add_test(NAME mb4_r049_${rate} COMMAND mb4_r049_tests ${rate})
endforeach()

add_executable(mb4_r050_tests Tests/r050.cpp)
add_test(NAME mb4_r050 COMMAND mb4_r050_tests)

add_executable(mb4_r051_tests Tests/r051.cpp)
add_test(NAME mb4_r051 COMMAND mb4_r051_tests)

add_executable(mb4_r052_tests Tests/r052.cpp)
add_test(NAME mb4_r052 COMMAND mb4_r052_tests)

add_executable(mb4_r053_tests Tests/r053.cpp)
add_test(NAME mb4_r053 COMMAND mb4_r053_tests)

add_executable(mb4_r054_tests Tests/r054.cpp)
foreach(rate 44100 48000 96000 192000)
  add_test(NAME mb4_r054_${rate} COMMAND mb4_r054_tests ${rate})
endforeach()

add_executable(mb4_r055_tests Tests/r055.cpp)
add_test(NAME mb4_r055 COMMAND mb4_r055_tests)


add_executable(mb4_r056_tests Tests/r056.cpp)
add_test(NAME mb4_r056 COMMAND mb4_r056_tests)

add_executable(mb4_r057_tests Tests/r057.cpp)
add_test(NAME mb4_r057 COMMAND mb4_r057_tests)

add_executable(mb4_r058_tests Tests/r058.cpp)
add_test(NAME mb4_r058 COMMAND mb4_r058_tests)

add_executable(mb4_r059_tests Tests/r059.cpp)
add_test(NAME mb4_r059 COMMAND mb4_r059_tests)

add_executable(mb4_r060_tests Tests/r060.cpp)
add_test(NAME mb4_r060 COMMAND mb4_r060_tests)

add_executable(mb4_r061_tests Tests/r061.cpp)
add_test(NAME mb4_r061 COMMAND mb4_r061_tests)

add_executable(mb4_r062_tests Tests/r062.cpp)
add_test(NAME mb4_r062 COMMAND mb4_r062_tests)

add_executable(mb4_r063_tests Tests/r063.cpp)
add_test(NAME mb4_r063 COMMAND mb4_r063_tests)

add_executable(mb4_r064_tests Tests/r064.cpp)
add_test(NAME mb4_r064 COMMAND mb4_r064_tests)

add_executable(mb4_r065_tests Tests/r065.cpp)
add_test(NAME mb4_r065 COMMAND mb4_r065_tests)
add_executable(mb4_r066_tests Tests/r066.cpp)
add_test(NAME mb4_r066 COMMAND mb4_r066_tests)

add_executable(mb4_r067_tests Tests/r067.cpp)
add_test(NAME mb4_r067 COMMAND mb4_r067_tests)

add_executable(mb4_r068_tests Tests/r068.cpp)
add_test(NAME mb4_r068 COMMAND mb4_r068_tests)

add_executable(mb4_r069_tests Tests/r069.cpp)
add_test(NAME mb4_r069 COMMAND mb4_r069_tests)

add_executable(mb4_r070_tests Tests/r070.cpp)
add_test(NAME mb4_r070 COMMAND mb4_r070_tests)

# Regression fixtures create multiple full-size engine/FFT states by value.
# Reserve sufficient stack on MSVC test executables only, not the plugin.
if(MSVC)
  get_property(_mb4_targets DIRECTORY PROPERTY BUILDSYSTEM_TARGETS)
  foreach(_target IN LISTS _mb4_targets)
    if(_target MATCHES "^mb4_.*tests$")
      target_link_options(${_target} PRIVATE /STACK:8388608)
    endif()
  endforeach()
endif()
add_executable(mb4_r071_tests Tests/r071.cpp)
add_test(NAME mb4_r071 COMMAND mb4_r071_tests)
add_executable(mb4_r073_tests Tests/r073.cpp)
add_test(NAME mb4_r073 COMMAND mb4_r073_tests)
if(MSVC)
  target_link_options(mb4_r073_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r074_tests Tests/r074.cpp)
add_test(NAME mb4_r074 COMMAND mb4_r074_tests)
if(MSVC)
  target_link_options(mb4_r074_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r075_tests Tests/r075.cpp)
add_test(NAME mb4_r075 COMMAND mb4_r075_tests)
if(MSVC)
  target_link_options(mb4_r075_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r076_tests Tests/r076.cpp)
add_test(NAME mb4_r076 COMMAND mb4_r076_tests)
if(MSVC)
  target_link_options(mb4_r076_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r077_tests Tests/r077.cpp)
add_test(NAME mb4_r077 COMMAND mb4_r077_tests)
if(MSVC)
  target_link_options(mb4_r077_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r078_tests Tests/r078.cpp)
add_test(NAME mb4_r078 COMMAND mb4_r078_tests)
if(MSVC)
  target_link_options(mb4_r078_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r079_tests Tests/r079.cpp)
add_test(NAME mb4_r079 COMMAND mb4_r079_tests)
if(MSVC)
  target_link_options(mb4_r079_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r080_tests Tests/r080.cpp)
add_test(NAME mb4_r080 COMMAND mb4_r080_tests)
if(MSVC)
  target_link_options(mb4_r080_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r081_tests Tests/r081.cpp)
add_test(NAME mb4_r081 COMMAND mb4_r081_tests)
if(MSVC)
  target_link_options(mb4_r081_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r082_tests Tests/r082.cpp)
add_test(NAME mb4_r082 COMMAND mb4_r082_tests)
if(MSVC)
  target_link_options(mb4_r082_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r083_tests Tests/r083.cpp)
add_test(NAME mb4_r083 COMMAND mb4_r083_tests)
if(MSVC)
  target_link_options(mb4_r083_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r084_tests Tests/r084.cpp)
add_test(NAME mb4_r084 COMMAND mb4_r084_tests)
if(MSVC)
  target_link_options(mb4_r084_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r085_tests Tests/r085.cpp)
add_test(NAME mb4_r085 COMMAND mb4_r085_tests)

add_executable(mb4_r088_tests Tests/r088.cpp)
add_test(NAME mb4_r088 COMMAND mb4_r088_tests)
if(MSVC)
  target_link_options(mb4_r088_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r091_tests Tests/r091.cpp)
add_test(NAME mb4_r091 COMMAND mb4_r091_tests)
if(MSVC)
  target_link_options(mb4_r091_tests PRIVATE /STACK:8388608)
endif()

add_executable(mb4_r093_tests Tests/r093.cpp)
add_test(NAME mb4_r093 COMMAND mb4_r093_tests)
add_test(NAME mb4_r093_manual_peak COMMAND mb4_ui_contract_tests --manual-peak)
if(MSVC)
  target_link_options(mb4_r093_tests PRIVATE /STACK:8388608)
endif()
