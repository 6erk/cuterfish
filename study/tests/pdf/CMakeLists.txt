cmake_minimum_required(VERSION 3.21)
project(PdfModuleTest LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Gui Svg Test DBus)
find_package(PkgConfig REQUIRED)
pkg_check_modules(POPPLERQt6 REQUIRED IMPORTED_TARGET poppler-qt6)
pkg_check_modules(CAIRO REQUIRED IMPORTED_TARGET cairo)

set(PDF_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src/pdf)
set(NOTES_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src/notes)
set(UI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src/ui)
set(SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../src)
add_library(pdfmodule STATIC
    ${NOTES_DIR}/FlowLayout.h
    ${NOTES_DIR}/FlowLayout.cpp
    ${UI_DIR}/Icons.h
    ${UI_DIR}/Icons.cpp
    ${UI_DIR}/Theme.h
    ${UI_DIR}/Theme.cpp
    ${PDF_DIR}/PdfDocumentModel.h
    ${PDF_DIR}/PdfDocumentModel.cpp
    ${PDF_DIR}/PdfExporter.h
    ${PDF_DIR}/PdfExporter.cpp
    ${PDF_DIR}/PdfPageCanvas.h
    ${PDF_DIR}/PdfPageCanvas.cpp
    ${PDF_DIR}/PdfEditorWidget.h
    ${PDF_DIR}/PdfEditorWidget.cpp
    ${PDF_DIR}/PenTray.h
    ${PDF_DIR}/PenTray.cpp
    ${PDF_DIR}/SignatureDialog.h
    ${PDF_DIR}/SignatureDialog.cpp
)
target_include_directories(pdfmodule PUBLIC ${PDF_DIR} ${SRC_DIR})
target_link_libraries(pdfmodule PUBLIC Qt6::Widgets Qt6::Gui Qt6::Svg Qt6::DBus PkgConfig::POPPLERQt6 PkgConfig::CAIRO)
target_compile_options(pdfmodule PRIVATE -Wall -Wextra)

add_executable(pdf_engine_test pdf_engine_test.cpp sample_pdf.h)
target_link_libraries(pdf_engine_test PRIVATE pdfmodule Qt6::Widgets Qt6::Gui PkgConfig::POPPLERQt6)
target_compile_options(pdf_engine_test PRIVATE -Wall -Wextra)

add_executable(pdf_ui_test pdf_ui_test.cpp sample_pdf.h)
target_link_libraries(pdf_ui_test PRIVATE pdfmodule Qt6::Widgets Qt6::Gui Qt6::Test PkgConfig::POPPLERQt6)
target_compile_options(pdf_ui_test PRIVATE -Wall -Wextra)

add_executable(pdf_stress pdf_stress.cpp)
target_link_libraries(pdf_stress PRIVATE pdfmodule Qt6::Widgets Qt6::Gui Qt6::Test PkgConfig::POPPLERQt6)
target_compile_options(pdf_stress PRIVATE -Wall -Wextra)
