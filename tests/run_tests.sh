#!/bin/sh
# BeepBoop's tests: the firmware's own code on a pretend FM-1 (tests/host_platform.c), with the address and
# undefined-behaviour sanitizers, plus the checks that keep a build safe for the chip.
#   tests/run_tests.sh            the tests
#   tests/run_tests.sh --shots    also the pictures and sounds, into build/shots (PNG with tools/ppm2png.py)
set -e
cd "$(dirname "$0")/.."
CC="${CC:-$(command -v gcc >/dev/null && echo gcc || echo clang)}"
mkdir -p build/host

# the chip has no FPU and no 64-bit division: refuse float and double in src/, and (with a clang that has a 32-bit
# RISC-V target, standing in for the chip) any call to the 64-bit division or float helpers the chip doesn't have
if grep -nE '\b(float|double)\b' src/*.c src/*.h; then
  echo "float or double in src/: the FM-1 has no FPU" >&2
  exit 1
fi
if command -v clang >/dev/null && command -v llvm-nm >/dev/null && clang -print-targets 2>/dev/null | grep -q riscv32; then
  mkdir -p build/rv32
  for f in src/*.c; do
    clang --target=riscv32-unknown-elf -march=rv32im -mabi=ilp32 -Os -ffreestanding -fno-builtin -nostdinc \
      -isystem "$(clang -print-resource-dir)/include" -Isrc -Iplatform -c "$f" -o "build/rv32/$(basename "$f" .c).o"
  done
  if llvm-nm -u build/rv32/*.o | grep -E '__(u?div|u?mod)di3|__[a-z]+[sd]f[0-9]|__fix|__float'; then
    echo "a 64-bit division or float arithmetic in src/: the FM-1 can't do it" >&2
    exit 1
  fi
fi

$CC -std=c99 -O1 -g -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Werror \
  -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer \
  -DBB_HOST -Isrc -Iplatform -Iplatform/gen \
  src/*.c tests/host_platform.c tests/test_main.c -o build/host/bbtest

if [ "$1" = "--shots" ]; then
  rm -rf build/shots && mkdir -p build/shots
  build/host/bbtest build/shots
  python3 tools/ppm2png.py build/shots
else
  build/host/bbtest
fi

# the emulator builds too (the same code, as WebAssembly)
python3 tools/build.py --web
