#!/bin/sh
# Builds and runs the tests on this computer. Needs only a C++ compiler.
#
#   tests/run.sh          all tests
#   tests/run.sh crash    only those with "crash" in their name
#   LOG=1 tests/run.sh    also shows what the firmware logs
set -eu
cd "$(dirname "$0")"

mkdir -p build
# app_main.cpp is the only file of the firmware that is not tested here.
sources=$(ls ../main/*.cpp | grep -v app_main.cpp)
# shellcheck disable=SC2086
${CXX:-c++} -std=gnu++17 -g -O1 -Wall -pthread \
    -fsanitize=address,undefined -fno-sanitize-recover=undefined \
    -Ifakes $sources ./*.cpp -o build/tests
exec build/tests "$@"
