#!/bin/zsh
set -eu
project_dir="$(cd "$(dirname "$0")" && pwd)"
qt_dir="${QT_ROOT:-$HOME/Qt/6.11.2/macos}"
cmake_bin="${CMAKE_BIN:-$HOME/Qt/Tools/CMake/CMake.app/Contents/bin/cmake}"
ctest_bin="$(dirname "$cmake_bin")/ctest"
"$cmake_bin" -S "$project_dir" -B "$project_dir/build" -DCMAKE_PREFIX_PATH="$qt_dir"
"$cmake_bin" --build "$project_dir/build" --parallel 4
"$ctest_bin" --test-dir "$project_dir/build" --output-on-failure
