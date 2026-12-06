#!/usr/bin/env bash
set -euo pipefail
hostname
lscpu | awk -F: '/^Model name/{print $2}'
g++ --version | head -1
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror bp-osd/stronger/frontier.cpp -o decode
python3 benchmark.py ./decode result
