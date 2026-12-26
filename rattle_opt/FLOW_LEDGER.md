# ArborX Rattlecage Flow Ledger (`rattle_opt/FLOW_LEDGER.md`)

- **Upstream:** `arborx/ArborX` (`4962aaf`, `BSD-3-Clause`, permissive)
- **Host:** AMD Ryzen 9 7900X3D (Zen 4, AVX-512), GCC 16.2.1, Zig 0.17.1, Rattle + AnTT
- **Proved Crate:** `//arborx_kernels:arborx_kernels` (`#![total]`, `proved = True`, **0 axioms**, **0 `unsafe`**, **0 duplicates** vs `@rattle_dsp_proofs//dsp_core` (`2bf953f98`), **0 `ud2`** in all 6 exported `arborx_rattle_*` symbols, `457` `%ymm` refs, `39` FMA insns)
- **Deduplication (`@rattle_dsp_proofs//dsp_core` `2bf953f98`):** Re-exported `U32_MOD`, `U64_MOD`, `zero32` (`Rattle.dsp_core.specs.Lanes`) and `shl32`, `shl64`, `expand2_u32`, `morton32_spec`, `expand2_u64`, `morton64_spec` (`Rattle.dsp_core.specs.Morton`); replaced local definitions of `expand_bits2_u32`, `morton32_scalar`, `expand_bits2_u32x8`, `expand_bits2_u64`, `morton64_scalar`, `expand_bits2_u64x4`, `load_u32x8`, `store_u32x8`, `load_u64x4`, `store_u64x4`, `load_f32x8`, `store_f32x8` with `dsp_core::*`; replaced local `u_bin_lane`, `u_splat_lane`, `elem_lane_f32` with `Rattle.dsp_core.specs.Lemmas.SimdLanes` and removed local `expand_bits2_u32x8-returns`, `expand_bits2_u64x4-returns`. `dup_scan.py --min 2 --extra "$PWD"`: **11 → 0**.
- **Additional 0-Axiom `ℚ` Geometric Theorems (`arborx_kernels/proofs/Lib.antt`):** `point_box_dist_sq_nonneg_q` (`0 ≤ dist²`), `point_box_dist_sq_inside_zero_q` (inside-box distance is `0`), `point_box_dist_sq_ge_axis_q` (axis-component lower bounds).
- **Regime C `ℝ` Forward Error Bound (`arborx_kernels/proofs/Lib.antt`, 0 axioms):** `point_box_dist_sq_near` proves `Near (whole 3 * s²) (whole 8 * ulp binary32 * s²)` for `add binary32 (add binary32 (mul binary32 dx dx) (mul binary32 dy dy)) (mul binary32 dz dz)` using `Estimate.{add, mul, given, check}` + `linear`.
- **Planted-Bug Rejection:** `morton32` mask mutation rejected RED by `bazel test //arborx_kernels:all` and restored cleanly; `point_box_dist_sq_near` error bound `whole 8 → whole 7` rejected RED (`NotByTheseFacts` from `linear`) and restored GREEN.

## Pinned CPU-0 Multi-Arm Benchmark (`N = 65536`, 25 rounds, `ns/elem`, lower is better)

| Kernel | Shipped C++ (`gen_oracle`) | Rattle-Base FFI | Rattle-Opt FFI (`libarborx_rattle.so`) | Zokkos (`src/ecosystem/arborx.zig`) | Parity |
|---|---:|---:|---:|---:|---|
| `morton32` | 0.3551 | 0.4735 | 0.4340 | **0.2918** (**1.22×**) | **0 bit diff** (`0xfd298e7a83b0bda8`) |
| `morton64` | 0.8185 | 1.1461 | 1.0915 | **0.5737** (**1.43×**) | **0 bit diff** (`0x58de9dc5012cef0a`) |
| `point_box_dist_f32` | 2.1796 | **0.4998** (4.36×) | **0.5111** (4.26×) | **0.4060** (**5.37×**) | **0 bit diff** (`0xa958d8cc0b2d4595`) |
