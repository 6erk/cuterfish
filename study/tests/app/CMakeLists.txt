cmake_minimum_required(VERSION 3.21)
project(CutefishStudyAppSmoke LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Test)

add_executable(app_smoke app_smoke.cpp)
target_link_libraries(app_smoke PRIVATE cutefish_study_lib Qt6::Test)
target_compile_options(app_smoke PRIVATE -Wall -Wextra)
