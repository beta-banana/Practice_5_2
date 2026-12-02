#!/bin/zsh
set -eu
project_dir="$(cd "$(dirname "$0")" && pwd)"
qt_dir="${QT_ROOT:-$HOME/Qt/6.11.2/macos}"
cmake_bin="${CMAKE_BIN:-$HOME/Qt/Tools/CMake/CMake.app/Contents/bin/cmake}"
"$cmake_bin" -S "$project_dir/vendor/qtwebsockets" -B "$project_dir/build-websockets" \
  -DCMAKE_PREFIX_PATH="$qt_dir" -DCMAKE_INSTALL_PREFIX="$project_dir/.qt-websockets" \
  -DQT_BUILD_TESTS=OFF -DQT_BUILD_EXAMPLES=OFF \
  -DQT_NO_XCODE_MIN_VERSION_CHECK=ON -DQT_NO_APPLE_SDK_MIN_VERSION_CHECK=ON
"$cmake_bin" --build "$project_dir/build-websockets" --parallel 4
"$cmake_bin" --install "$project_dir/build-websockets"
