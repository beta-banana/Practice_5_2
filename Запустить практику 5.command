#!/bin/zsh
set -eu
project_dir="$(cd "$(dirname "$0")" && pwd)"
if [[ -d "$project_dir/Практика 5.app" ]]; then
  open "$project_dir/Практика 5.app"
else
  open "$project_dir/build/GroundStation.app"
fi
