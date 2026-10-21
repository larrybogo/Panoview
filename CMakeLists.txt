cmake_minimum_required(VERSION 3.16)
project(panoview VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets Concurrent)
find_package(OpenCV REQUIRED)

add_executable(panoview
    src/viewer.cpp
    src/viewer.h
    src/viewstate.h
    src/viewstate.cpp
    src/shaders.h
    src/inpainter.h
    src/inpainter.cpp
    src/filmstrip.h
    src/main.cpp
)

target_link_libraries(panoview PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Concurrent
    ${OpenCV_LIBS}
)

set_target_properties(panoview PROPERTIES
    INSTALL_RPATH "$ORIGIN"
    PREFIX ""
)

# --- Install sample images ---
install(DIRECTORY "/home/des/panoview-1.0.0/Sample 360  panos/" DESTINATION "share/panoview/Sample 360 panos" USE_SOURCE_PERMISSIONS)

# --- Install icon ---
install(FILES "/home/des/panoview-1.0.0/panoview icon.png" DESTINATION /usr/share/pixmaps/)

# --- Install logo ---
install(FILES "/home/des/panoview-1.0.0/Panoview logo.png" DESTINATION /opt/panoview/share/panoview/)

# --- Install desktop entry ---
install(FILES "/home/des/panoview-1.0.0/panoview.desktop" DESTINATION /usr/share/applications/)

# --- Install rules ---
install(TARGETS panoview DESTINATION /usr/local/bin)

# --- CPack DEB config ---
set(CPACK_PACKAGE_NAME "panoview")
set(CPACK_PACKAGE_VERSION "1.0.0")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "360 panorama viewer")
set(CPACK_PACKAGE_CONTACT "des <des@example.com>")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "des")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_DEPENDS "libgl1 | libgl1-mesa-glx")
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGING_INSTALL_PREFIX "/opt/panoview")
set(CPACK_OUTPUT_FILE_PREFIX "${CMAKE_BINARY_DIR}")

include(CPack)
