#!/bin/sh
set -eu
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT HUP INT TERM
${CC_HOST:-cc} -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -Isrc $(find src -name '*.c' ! -name imu_sensor.c ! -name temperature_sensor.c) tests/host_sensor_stubs.c -pthread -lm -o "$work/pm"
python3 tests/check_application.py "$work/pm"
${CC_HOST:-cc} -std=c11 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror tests/test_temperature_decode.c -lm -o "$work/temp"
"$work/temp"
