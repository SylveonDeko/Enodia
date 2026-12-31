cmake_minimum_required(VERSION 3.16)
project(hekate-usb CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
find_package(Threads REQUIRED)

add_library(hekate-usb-core STATIC scsi.cpp usb_bot.cpp uart_dev.cpp sha256.cpp hekate.cpp)
target_link_libraries(hekate-usb-core PUBLIC PkgConfig::LIBUSB Threads::Threads)
target_compile_options(hekate-usb-core PRIVATE -Wall -Wextra -O2)
target_include_directories(hekate-usb-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(hekate-usb main.cpp)
target_compile_options(hekate-usb PRIVATE -Wall -Wextra -O2)
target_link_libraries(hekate-usb PRIVATE hekate-usb-core)

find_package(Qt6 COMPONENTS Widgets QUIET)
if(Qt6_FOUND)
	set(CMAKE_AUTOMOC ON)
	add_executable(hekate-usb-gui gui/main_gui.cpp gui/mainwindow.cpp gui/mainwindow.hpp)
	target_compile_options(hekate-usb-gui PRIVATE -Wall -Wextra -O2)
	target_link_libraries(hekate-usb-gui PRIVATE hekate-usb-core Qt6::Widgets)
else()
	message(STATUS "Qt6 Widgets not found, building the CLI only")
endif()
