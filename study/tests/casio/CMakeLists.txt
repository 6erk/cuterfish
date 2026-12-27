cmake_minimum_required(VERSION 3.21)
project(CasioCalculatorTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

if(NOT CASIO_SRC_DIR)
    get_filename_component(CASIO_SRC_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../src/casio" ABSOLUTE)
endif()

find_package(Qt6 REQUIRED COMPONENTS Widgets Test)

add_library(casio_module STATIC
    ${CASIO_SRC_DIR}/CasioEngine.cpp
    ${CASIO_SRC_DIR}/CasioEngine.h
    ${CASIO_SRC_DIR}/CasioCalculator.cpp
    ${CASIO_SRC_DIR}/CasioCalculator.h
)
target_include_directories(casio_module PUBLIC ${CASIO_SRC_DIR})
target_link_libraries(casio_module PUBLIC Qt6::Widgets)
target_compile_options(casio_module PRIVATE -Wall -Wextra)

add_executable(engine_test engine_test.cpp)
target_link_libraries(engine_test PRIVATE casio_module)
target_compile_options(engine_test PRIVATE -Wall -Wextra)

add_executable(ui_test ui_test.cpp)
target_link_libraries(ui_test PRIVATE casio_module Qt6::Test)
target_compile_options(ui_test PRIVATE -Wall -Wextra)
