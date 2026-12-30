#!/bin/bash
# Linux host. Use the UCRT64 Qt SDK and a POSIX-thread MinGW compiler.
set -eu
: "${win:?Set win to the extracted MSYS2 ucrt64 directory}"
trip=${trip:-x86_64-w64-mingw32ucrt}
q=$win/include/qt6
mkdir -p build/win
cat >build/win/build.ninja <<NINJA
cxx = $trip-g++
rule cc
  command = \$cxx -std=c++20 -O2 -DNDEBUG -DUNICODE -D_UNICODE -DNOMINMAX -I. -isystem $q -isystem $q/QtCore -isystem $q/QtGui -isystem $q/QtWidgets -isystem $q/QtSvg -isystem $win/include -MMD -MF \$out.d -c \$in -o \$out
  depfile = \$out.d
rule link
  command = \$cxx -s \$flags -o \$out \$in -L$win/lib -lQt6OpenGLWidgets -lQt6OpenGL -lQt6Widgets -lQt6Svg -lQt6Gui -lQt6Core -larchive -lwebp
build build/win/automation.o: cc core/automation.cpp
build build/win/alignment.o: cc core/alignment.cpp
build build/win/project.o: cc core/project.cpp
build build/win/camera.o: cc core/camera.cpp
build build/win/package.o: cc core/package.cpp
build build/win/cpu.o: cc render/cpu.cpp
build build/win/video.o: cc render/video.cpp
build build/win/device.o: cc app/device.cpp
build build/win/editor.o: cc app/editor.cpp
build build/win/cli.o: cc app/cli.cpp
build build/win/test.o: cc tests/core.cpp
build build/win/omegazoom.exe: link build/win/editor.o build/win/cli.o build/win/project.o build/win/camera.o build/win/package.o build/win/cpu.o build/win/video.o build/win/device.o build/win/alignment.o build/win/automation.o
  flags = -mwindows
build build/win/zoomtests.exe: link build/win/test.o build/win/project.o build/win/camera.o build/win/package.o build/win/cpu.o build/win/video.o build/win/device.o build/win/alignment.o build/win/automation.o
NINJA
ninja -f build/win/build.ninja -j "${JOBS:-3}"
