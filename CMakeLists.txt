cmake_minimum_required(VERSION 3.16)
project(asistente_terminal LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets WebEngineWidgets)
# Si usas Qt5, cambia Qt6 por Qt5 arriba

add_executable(asistente_terminal
    main.cpp
    mainwindow.cpp
    mainwindow.h
)

target_link_libraries(asistente_terminal PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::WebEngineWidgets
    util
)

# Instalación
install(TARGETS asistente_terminal DESTINATION bin)
