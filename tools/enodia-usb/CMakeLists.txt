cmake_minimum_required(VERSION 3.16)
project(enodia-usb CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBUSB REQUIRED IMPORTED_TARGET libusb-1.0)
find_package(Threads REQUIRED)

add_library(enodia-usb-core STATIC scsi.cpp usb_bot.cpp uart_dev.cpp sha256.cpp hekate.cpp)
target_link_libraries(enodia-usb-core PUBLIC PkgConfig::LIBUSB Threads::Threads)
target_compile_options(enodia-usb-core PRIVATE -Wall -Wextra -O2)
target_include_directories(enodia-usb-core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_executable(enodia-usb main.cpp)
target_compile_options(enodia-usb PRIVATE -Wall -Wextra -O2)
target_link_libraries(enodia-usb PRIVATE enodia-usb-core)

find_package(Qt6 6.5 COMPONENTS Widgets QUIET)
if(Qt6_FOUND)
	set(CMAKE_AUTOMOC ON)
	add_executable(enodia-usb-gui gui/main_gui.cpp gui/mainwindow.cpp gui/mainwindow.hpp)
	target_compile_options(enodia-usb-gui PRIVATE -Wall -Wextra -O2)
	target_link_libraries(enodia-usb-gui PRIVATE enodia-usb-core Qt6::Widgets)
else()
	message(STATUS "Qt 6.5 Widgets not found, building the CLI only")
endif()
