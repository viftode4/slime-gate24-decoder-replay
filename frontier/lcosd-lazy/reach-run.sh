#!/usr/bin/env bash
set -euo pipefail
hostname
lscpu | awk -F: '/^Model name/{print $2}'
g++ --version | head -1
g++ -std=c++17 -O3 -march=native -Wall -Wextra -Werror -DUCUP_PROJECTED bp-osd/stronger/frontier.cpp -o decode
UCUP_PROJECTED=1 python3 benchmark.py ./decode result
