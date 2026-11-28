# Standalone unit tests of the Trunk Tracker's Qt-free parts (not part of the SDRangel build):
#   cmake -S plugins/feature/trunktracker/tests -B build-tt-tests && cmake --build build-tt-tests && ctest --test-dir build-tt-tests
cmake_minimum_required(VERSION 3.16)
project(trunktracker_tests CXX)
set(CMAKE_CXX_STANDARD 17)
set(SRC ${CMAKE_CURRENT_SOURCE_DIR}/../../../..)
set(TT ${CMAKE_CURRENT_SOURCE_DIR}/..)
set(DSD ${SRC}/plugins/channelrx/demoddsd)
set(DV ${SRC}/sdrbase/dsp/dv)
include_directories(${TT} ${DSD} ${DV} ${SRC}/sdrbase ${SRC}/exports)
# sdrbase sources are compiled into the tests, not imported from sdrbase.dll
add_compile_definitions(sdrangel_STATIC)
add_executable(test_controller test_controller.cpp ${TT}/trunktrackercontroller.cpp)
add_executable(test_playlist test_playlist.cpp ${TT}/trunktrackerplaylist.cpp ${TT}/trunktrackercontroller.cpp)
add_executable(test_trunking test_trunking.cpp ${DSD}/dsdp25trunking.cpp ${DV}/dvp25.cpp ${DV}/dvblockcode.cpp ${DV}/dvbits.cpp ${DV}/dvcrc.cpp ${DV}/dvreedsolomon.cpp ${DV}/dvconvolutional.cpp)
enable_testing()
add_test(NAME controller COMMAND test_controller)
add_test(NAME playlist COMMAND test_playlist WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
add_test(NAME trunking COMMAND test_trunking)
