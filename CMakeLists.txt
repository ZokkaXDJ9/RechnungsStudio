cmake_minimum_required(VERSION 3.21)

project(RechnungsStudio VERSION 1.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Widgets PrintSupport Sql Svg Network)

qt_standard_project_setup()

set(SOURCES
    src/main.cpp
    src/core/Format.cpp
    src/core/Models.cpp
    src/core/Countries.cpp
    src/core/Database.cpp
    src/core/AuditExport.cpp
    src/core/License.cpp
    src/core/TaxRules.cpp
    src/core/Validation.cpp
    src/output/GiroCode.cpp
    src/output/InvoiceRenderer.cpp
    src/output/XRechnungWriter.cpp
    src/output/Exporter.cpp
    src/ui/SettingsPages.cpp
    src/ui/SetupWizard.cpp
    src/ui/SettingsDialog.cpp
    src/ui/CustomerDialog.cpp
    src/ui/PreviewWidget.cpp
    src/ui/InvoiceEditor.cpp
    src/ui/MainWindow.cpp
    src/ui/LicenseDialog.cpp
    src/update/Updater.cpp
    third_party/qrcodegen/qrcodegen.cpp
    resources/resources.qrc
)

if(WIN32)
    set(APP_ICON_PATH "${CMAKE_CURRENT_SOURCE_DIR}/resources/app.ico")
    configure_file(resources/app.rc.in "${CMAKE_CURRENT_BINARY_DIR}/app.rc" @ONLY)
    list(APPEND SOURCES "${CMAKE_CURRENT_BINARY_DIR}/app.rc")
endif()

qt_add_executable(RechnungsStudio WIN32 ${SOURCES})

target_include_directories(RechnungsStudio PRIVATE src third_party/qrcodegen)
target_compile_definitions(RechnungsStudio PRIVATE
    APP_VERSION="${PROJECT_VERSION}"
    UNICODE _UNICODE)
if(MSVC)
    target_compile_options(RechnungsStudio PRIVATE /utf-8 /W3 /permissive-)
endif()

target_link_libraries(RechnungsStudio PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::PrintSupport Qt6::Sql Qt6::Svg Qt6::Network bcrypt)

install(TARGETS RechnungsStudio RUNTIME DESTINATION .)
