cmake_minimum_required(VERSION 3.20)
project(mkwii_ps4_smoke LANGUAGES C CXX ASM)

if(NOT PS4 OR NOT CMAKE_CROSSCOMPILING)
    message(FATAL_ERROR "Configure with the OpenOrbis/ps4-kit PS4 toolchain file")
endif()

set(PS4_KIT_DIR "$ENV{PS4_KIT}" CACHE PATH "Path to the ps4-kit checkout")
if(NOT EXISTS "${PS4_KIT_DIR}/ps4-kit.cmake")
    message(FATAL_ERROR "Set PS4_KIT_DIR to a ps4-kit checkout containing ps4-kit.cmake")
endif()

include("${PS4_KIT_DIR}/ps4-kit.cmake")

add_executable(mkwii_ps4_smoke smoke/main.c)
target_compile_features(mkwii_ps4_smoke PRIVATE c_std_11)
target_compile_options(mkwii_ps4_smoke PRIVATE -Wall -Wextra -Werror)

ps4_kit_app(mkwii_ps4_smoke)

add_executable(mkwii_ps4_diagnostics diagnostics/main.cpp)
target_compile_features(mkwii_ps4_diagnostics PRIVATE cxx_std_20)
target_compile_options(mkwii_ps4_diagnostics PRIVATE -Wall -Wextra -Werror)
target_include_directories(mkwii_ps4_diagnostics PRIVATE "${PS4_KIT_DIR}/samples/mic-test")
target_link_libraries(mkwii_ps4_diagnostics PRIVATE
    -lSceAudioOut
    -lScePad
    -lSceSystemService
    -lSceUserService
    -lSceVideoOut
    -lm
)
ps4_kit_app(mkwii_ps4_diagnostics)
