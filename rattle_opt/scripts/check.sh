#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"
RATTLE_DSP="${RATTLE_DSP:-/home/offlineartisan/rattle}"
cd "$ROOT"
bazel test --disk_cache="$CACHE" --nocache_test_results //arborx_kernels:all
bazel build --disk_cache="$CACHE" //:arborx_bridge //:libarborx_rattle.so
cp -f bazel-bin/libarborx_rattle.so build/libarborx_rattle.so
if rg -n '^\s*axiom\b|\bunproved\b|proved\s*=\s*False' arborx_kernels src proofs BUILD.bazel; then exit 1; fi
if python3 "$RATTLE_DSP/docs/dsp/tools/dup_scan.py" --min 2 --extra "$ROOT" | grep -q "DUPLICATE"; then exit 1; fi
g++ -O3 -std=c++20 -march=znver4 -fno-fast-math -ffp-contract=off -Wall -Wextra -Werror \
    -Iinclude c_harness/test_rattle_ffi.cpp -Lbuild -Wl,-rpath,"$ROOT/build" -larborx_rattle -lm \
    -o build/test_rattle_ffi
taskset -c 0 ./build/test_rattle_ffi --oracle-dir oracle --rounds 5
echo "ARBORX RATTLECAGE ALL GATES PASSED"
