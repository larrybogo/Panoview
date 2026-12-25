cmake_minimum_required(VERSION 3.16)
project(panoview VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

# The viewer uses Qt6 (including the Network module for update checks) and
# OpenGL only. No OpenCV or Python runtime is required.
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets OpenGL OpenGLWidgets Concurrent Network)

add_executable(panoview
    src/main.cpp
    src/mainwindow.cpp
    src/mainwindow.h
    src/viewer.cpp
    src/viewer.h
    src/imageloader.cpp
    src/imageloader.h
    src/filmstrip.cpp
    src/filmstrip.h
    src/preferencesdialog.cpp
    src/preferencesdialog.h
    src/updater.cpp
    src/updater.h
    src/theme.cpp
    src/theme.h
    src/version.h
    src/viewstate.h
    src/shaders.h
    src/resources.qrc
)

target_include_directories(panoview PRIVATE src)
target_compile_definitions(panoview PRIVATE PANOVIEW_VERSION="${PROJECT_VERSION}")
target_link_libraries(panoview PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::OpenGL Qt6::OpenGLWidgets Qt6::Concurrent Qt6::Network
)

set_target_properties(panoview PROPERTIES
    INSTALL_RPATH "$ORIGIN"
    PREFIX ""
)

# All destinations are relative to the install prefix.  The previous file
# hard-coded the author's /home/des/panoview-1.0.0 tree and /opt/panoview,
# which is why a .deb built elsewhere shipped without its samples or logo.
install(TARGETS panoview RUNTIME DESTINATION bin)
# Panostitch 1.0.100.26 detects external 360-degree viewers by the historical
# command name "panoviewer". A thin wrapper keeps that integration working
# without changing the installed viewer name.
install(PROGRAMS "${CMAKE_SOURCE_DIR}/packaging/panoviewer" DESTINATION bin)
install(DIRECTORY "${CMAKE_SOURCE_DIR}/Sample 360  panos/"
        DESTINATION "share/panoview/Sample 360 panos"
        USE_SOURCE_PERMISSIONS)
install(FILES "${CMAKE_SOURCE_DIR}/assets/panoview.png"
        DESTINATION "share/panoview" RENAME "panoview.png")
install(FILES "${CMAKE_SOURCE_DIR}/assets/panoview.png"
        DESTINATION "share/icons/hicolor/512x512/apps" RENAME "panoview.png")
install(FILES "${CMAKE_SOURCE_DIR}/panoview.desktop"
        DESTINATION "share/applications")
install(FILES
        "${CMAKE_SOURCE_DIR}/README.md"
        "${CMAKE_SOURCE_DIR}/CHANGELOG.md"
        "${CMAKE_SOURCE_DIR}/LICENSE"
        DESTINATION "share/doc/panoview")
install(FILES
        "${CMAKE_SOURCE_DIR}/docs/ARCHITECTURE.md"
        "${CMAKE_SOURCE_DIR}/docs/RELEASING.md"
        DESTINATION "share/doc/panoview")

set(CPACK_PACKAGE_NAME "panoview")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "PanoView - professional 360 degree panorama viewer")
set(CPACK_PACKAGE_VENDOR "PANO SOFTWARE")
set(CPACK_PACKAGE_CONTACT "Larry Bogo")
set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Larry Bogo")
set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/larrybogo/Panoview")
set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
set(CPACK_DEBIAN_PACKAGE_ARCHITECTURE "amd64")
set(CPACK_DEBIAN_PACKAGE_SECTION "graphics")
set(CPACK_GENERATOR "DEB")
set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
set(CPACK_OUTPUT_FILE_PREFIX "${CMAKE_BINARY_DIR}")

include(CPack)
