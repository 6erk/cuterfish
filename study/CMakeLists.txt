cmake_minimum_required(VERSION 3.21)
project(CutefishStudy VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS Widgets Svg Sql DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLERQt6 REQUIRED IMPORTED_TARGET poppler-qt6)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)

set(STUDY_LIB_SOURCES
    src/MainWindow.h
    src/MainWindow.cpp
    src/ui/Theme.h
    src/ui/Theme.cpp
    src/ui/Icons.h
    src/ui/Icons.cpp
    src/ui/ShellWidgets.h
    src/ui/ShellWidgets.cpp

    src/notes/NotesWidget.h
    src/notes/NotesWidget.cpp
    src/notes/LatexRenderer.h
    src/notes/LatexRenderer.cpp
    src/notes/MarkdownExport.h
    src/notes/MarkdownExport.cpp
    src/notes/MarkdownHighlighter.h
    src/notes/MarkdownHighlighter.cpp
    src/notes/MathSyntax.h
    src/notes/MathSyntax.cpp
    src/notes/FlowLayout.h
    src/notes/FlowLayout.cpp

    src/pdf/PdfDocumentModel.h
    src/pdf/PdfDocumentModel.cpp
    src/pdf/PdfExporter.h
    src/pdf/PdfExporter.cpp
    src/pdf/PdfPageCanvas.h
    src/pdf/PdfPageCanvas.cpp
    src/pdf/PdfEditorWidget.h
    src/pdf/PdfEditorWidget.cpp
    src/pdf/PenTray.h
    src/pdf/PenTray.cpp
    src/pdf/SignatureDialog.h
    src/pdf/SignatureDialog.cpp

    src/helper/HelperEngine.h
    src/helper/HelperEngine.cpp
    src/helper/HelperPanel.h
    src/helper/HelperPanel.cpp
    src/helper/StudyPlanner.h
    src/helper/StudyPlanner.cpp

    src/planner/StudyStore.h
    src/planner/StudyStore.cpp
    src/planner/CalendarWidget.h
    src/planner/CalendarWidget.cpp
    src/planner/EventDialog.h
    src/planner/EventDialog.cpp
    src/planner/DashboardPage.h
    src/planner/DashboardPage.cpp
    src/planner/PlannerPage.h
    src/planner/PlannerPage.cpp
    src/planner/PlannerStyle.h
    src/planner/PlannerStyle.cpp

    src/casio/CasioCalculator.h
    src/casio/CasioCalculator.cpp
    src/casio/CasioEngine.h
    src/casio/CasioEngine.cpp
)

add_library(cutefish_study_lib STATIC ${STUDY_LIB_SOURCES})
target_include_directories(cutefish_study_lib PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/notes
    ${CMAKE_CURRENT_SOURCE_DIR}/src/pdf
    ${CMAKE_CURRENT_SOURCE_DIR}/src/planner
    ${CMAKE_CURRENT_SOURCE_DIR}/src/casio
    ${CMAKE_CURRENT_SOURCE_DIR}/src/helper
    ${CMAKE_CURRENT_SOURCE_DIR}/src/ui
)
target_link_libraries(cutefish_study_lib PUBLIC
    Qt6::Widgets
    Qt6::Svg
    Qt6::Sql
    Qt6::DBus
    PkgConfig::POPPLERQt6
    PkgConfig::CAIRO
)
target_compile_options(cutefish_study_lib PRIVATE -Wall -Wextra)

add_executable(cutefish-study src/main.cpp resources/study.qrc)
target_link_libraries(cutefish-study PRIVATE cutefish_study_lib)
target_compile_options(cutefish-study PRIVATE -Wall -Wextra)

include(GNUInstallDirs)
install(TARGETS cutefish-study RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES resources/cutefish-study.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES resources/cutefish-study.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps)

include(CTest)
if(BUILD_TESTING AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/app/CMakeLists.txt")
    add_subdirectory(tests/app)
endif()
