#!/usr/bin/env sh
set -eu
out="host-tests"
trap 'rm -f "${out}.exe" "${out}.pdb"' EXIT INT TERM
CC="${CC:-cc}"
# CC may contain arguments, for example: CC="zig cc" sh tools/run_host_tests.sh
$CC -std=c11 -Wall -Wextra -Werror -Ifirmware/include \
  firmware/src/control_logic.c firmware/src/motion_detector.c \
  firmware/src/telemetry_format.c firmware/test/test_logic.c \
  -lm -o "${out}.exe"
"./${out}.exe"
printf '%s\n' 'Host logic checks passed.'
