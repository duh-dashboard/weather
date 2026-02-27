cmake_minimum_required(VERSION 3.21)
project(weather-widget VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
include(GNUInstallDirs)

if(NOT TARGET widget-sdk)
    find_package(widget-sdk REQUIRED)
endif()

add_library(weather-widget MODULE
    WeatherWidget.cpp
    WeatherWidget.h
)

target_link_libraries(weather-widget PRIVATE Qt6::Widgets Qt6::Network widget-sdk)
target_compile_definitions(weather-widget PRIVATE DASHBOARD_WIDGET_LIBRARY)

set_target_properties(weather-widget PROPERTIES
    LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/plugins
)

install(TARGETS weather-widget
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/dashboard/plugins
)
install(FILES weather.json
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/dashboard/plugins
)
