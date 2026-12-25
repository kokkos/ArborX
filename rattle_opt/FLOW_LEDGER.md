# ArborX Rattlecage Flow Ledger (`rattle_opt/FLOW_LEDGER.md`)

- **Upstream:** `arborx/ArborX` (`4962aaf`, `BSD-3-Clause`, permissive)
- **Host:** AMD Ryzen 9 7900X3D (Zen 4, AVX-512), GCC 16.2.1, Zig 0.17.1, Rattle + AnTT
- **Proved Crate:** `//arborx_kernels:arborx_kernels` (`#![total]`, `proved = True`, **0 axioms**, **0 `unsafe`**, **0 duplicates**, **0 `ud2`** in all 6 exported `arborx_rattle_*` symbols, `457` `%ymm` refs, `39` FMA insns)
- **Planted-Bug Rejection:** `morton32` mask mutation rejected RED by `bazel test //arborx_kernels:all` and restored cleanly.

## Pinned CPU-0 Multi-Arm Benchmark (`N = 65536`, 25 rounds, `ns/elem`, lower is better)

| Kernel | Shipped C++ (`gen_oracle`) | Rattle-Base FFI | Rattle-Opt FFI (`libarborx_rattle.so`) | Zokkos (`src/ecosystem/arborx.zig`) | Parity |
|---|---:|---:|---:|---:|---|
| `morton32` | 0.3551 | 0.4735 | 0.4340 | **0.2918** (**1.22×**) | **0 bit diff** (`0xfd298e7a83b0bda8`) |
| `morton64` | 0.8185 | 1.1461 | 1.0915 | **0.5737** (**1.43×**) | **0 bit diff** (`0x58de9dc5012cef0a`) |
| `point_box_dist_f32` | 2.1796 | **0.4998** (4.36×) | **0.5111** (4.26×) | **0.4060** (**5.37×**) | **0 bit diff** (`0xa958d8cc0b2d4595`) |
