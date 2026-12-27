cmake_minimum_required(VERSION 3.21)
project(CutefishStudyPlannerTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Sql Test DBus)

add_executable(planner_tests
    test_planner.cpp
    ../../src/planner/StudyStore.cpp
    ../../src/planner/CalendarWidget.cpp
    ../../src/planner/EventDialog.cpp
    ../../src/planner/DashboardPage.cpp
    ../../src/planner/PlannerPage.cpp
    ../../src/planner/PlannerStyle.cpp
    ../../src/planner/StudyStore.h
    ../../src/planner/CalendarWidget.h
    ../../src/planner/EventDialog.h
    ../../src/planner/DashboardPage.h
    ../../src/planner/PlannerPage.h
    ../../src/planner/PlannerStyle.h
    ../../src/ui/Theme.cpp
    ../../src/ui/Theme.h
)
target_include_directories(planner_tests PRIVATE ../../src/planner)
target_compile_options(planner_tests PRIVATE -Wall -Wextra)
target_link_libraries(planner_tests PRIVATE Qt6::Widgets Qt6::Sql Qt6::Test Qt6::DBus)
