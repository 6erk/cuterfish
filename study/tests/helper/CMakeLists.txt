cmake_minimum_required(VERSION 3.21)
project(HelperModuleTest LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLERQt6 REQUIRED IMPORTED_TARGET poppler-qt6)

set(HELPER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src/helper)
set(PLANNER_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src/planner)
add_executable(helper_test
    helper_test.cpp
    ${HELPER_DIR}/HelperEngine.h
    ${HELPER_DIR}/HelperEngine.cpp
    ${HELPER_DIR}/StudyPlanner.h
    ${HELPER_DIR}/StudyPlanner.cpp
)
target_include_directories(helper_test PRIVATE ${HELPER_DIR} ${PLANNER_DIR})
target_link_libraries(helper_test PRIVATE Qt6::Core Qt6::Gui PkgConfig::POPPLERQt6)
target_compile_options(helper_test PRIVATE -Wall -Wextra)
