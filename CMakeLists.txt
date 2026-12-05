# Evenkeel FM1 - the desktop side: the tools that make the pocket wave ROM and voice banks from Evenkeel's data, and
# the tests that hold the pocket engine (engine/) against Evenkeel's own. They use Evenkeel's core library, from a
# copy of Evenkeel next to this folder (or set EVENKEEL_DIR). The engine itself (engine/) needs none of this.
cmake_minimum_required(VERSION 3.22)
project(EvenkeelFM1 VERSION 0.6.2 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_STANDARD 11)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()
set(EVENKEEL_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../evenkeel" CACHE PATH "Where Evenkeel's source is")
if(NOT EXISTS "${EVENKEEL_DIR}/core/FmEngine.h")
  message(FATAL_ERROR "Evenkeel's source isn't at ${EVENKEEL_DIR}; set EVENKEEL_DIR")
endif()
file(GLOB EVK_CORE_SOURCES "${EVENKEEL_DIR}/core/*.cpp")
add_library(evenkeel_core STATIC ${EVK_CORE_SOURCES})
target_include_directories(evenkeel_core PUBLIC "${EVENKEEL_DIR}/core")

# the engine, as the device builds it
add_library(evkp STATIC engine/evkp.c engine/evkp_fx.c engine/evkp_arp.c engine/evkp_vf.c)
target_include_directories(evkp PUBLIC engine)

# Evenkeel's data in the pocket's formats
add_library(pocket_desktop STATIC desktop/PocketRom.cpp desktop/PocketVoice.cpp)
target_include_directories(pocket_desktop PUBLIC desktop)
target_link_libraries(pocket_desktop PUBLIC evenkeel_core evkp)

foreach(t evk_pocketrom evk_pocketbank pocket_test pocket_engine_test pocket_poly_test pocket_qa pocket_multi_test pocket_vf_test gen_vf_presets pocket_fx_test)
  add_executable(${t} tools/${t}.cpp)
  target_include_directories(${t} PRIVATE "${EVENKEEL_DIR}/tools")
  target_link_libraries(${t} PRIVATE pocket_desktop)
endforeach()
add_executable(pocket_arp_test tools/pocket_arp_test.c)
add_executable(pocket_cost tools/pocket_cost.cpp)
target_link_libraries(pocket_cost PRIVATE evkp)
add_executable(evk_pocketwaves tools/evk_pocketwaves.cpp)
target_include_directories(evk_pocketwaves PRIVATE "${EVENKEEL_DIR}/core")

# the factory voices: our own, tuned to recordings of the SY77's presets (tools/factory)
add_executable(fac_fit tools/factory/fac_fit.cpp)
target_link_libraries(fac_fit PRIVATE pocket_desktop)
