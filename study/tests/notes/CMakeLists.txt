cmake_minimum_required(VERSION 3.21)
project(notes_module_test LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLERQt6 REQUIRED IMPORTED_TARGET poppler-qt6)

set(NOTES_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../src/notes")
set(UI_SRC "${CMAKE_CURRENT_SOURCE_DIR}/../../src/ui")

add_executable(notes_test
    main.cpp
    "${NOTES_SRC}/NotesWidget.cpp"
    "${NOTES_SRC}/NotesWidget.h"
    "${NOTES_SRC}/LatexRenderer.cpp"
    "${NOTES_SRC}/LatexRenderer.h"
    "${NOTES_SRC}/MarkdownExport.cpp"
    "${NOTES_SRC}/MarkdownExport.h"
    "${NOTES_SRC}/MathSyntax.cpp"
    "${NOTES_SRC}/MathSyntax.h"
    "${NOTES_SRC}/MarkdownHighlighter.cpp"
    "${NOTES_SRC}/MarkdownHighlighter.h"
    "${NOTES_SRC}/FlowLayout.cpp"
    "${NOTES_SRC}/FlowLayout.h"
    "${UI_SRC}/Icons.cpp"
    "${UI_SRC}/Icons.h"
    "${UI_SRC}/Theme.cpp"
    "${UI_SRC}/Theme.h"
)

target_include_directories(notes_test PRIVATE "${NOTES_SRC}" "${UI_SRC}" "${NOTES_SRC}/..")
target_compile_options(notes_test PRIVATE -Wall -Wextra)
target_link_libraries(notes_test PRIVATE Qt6::Widgets Qt6::DBus PkgConfig::POPPLERQt6)
