#!/usr/bin/env bash
set -euo pipefail
sudo apt-get update
sudo apt-get install -y build-essential cmake zlib1g-dev libsdl2-2.0-0 libcairo2
printf '%s\n' 'Now run cmake -S . -B build -DCMAKE_BUILD_TYPE=Release, then cmake --build build.'
