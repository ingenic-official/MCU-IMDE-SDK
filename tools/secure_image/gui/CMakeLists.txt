# Qt configuration tool launched by secure_image_gui.sh.
# Key generation and export are delegated to secure_image.py.
cmake_minimum_required(VERSION 3.16)
project(secure_image_gui LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

# Qt 5.7 or later provides QOverload for the int signal overload.
find_package(Qt5 5.7 REQUIRED COMPONENTS Core Gui Widgets)

add_executable(secure_image_gui
    main.cpp
    mainwindow.cpp
    mainwindow.h
    autodevcfg.cpp
    autodevcfg.h
    configio.cpp
    configio.h
)
target_link_libraries(secure_image_gui PRIVATE Qt5::Core Qt5::Gui Qt5::Widgets)
