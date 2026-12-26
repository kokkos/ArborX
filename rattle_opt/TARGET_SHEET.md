# ArborX Rattlecage Target Sheet (`rattle_opt/TARGET_SHEET.md`)

## 1. Repository & Upstream Policy
- **Upstream URL:** `https://github.com/arborx/ArborX` (shallow clone `4962aaf`, branch `master`)
- **Root License:** `BSD-3-Clause` (`ArborX/LICENSE`)
- **Per-File License Audit:**
  - `src/spatial/detail/ArborX_MortonCode.hpp`: `SPDX-License-Identifier: BSD-3-Clause` (permissive)
  - `src/geometry/ArborX_Box.hpp`: `SPDX-License-Identifier: BSD-3-Clause` (permissive)
  - `src/geometry/algorithms/ArborX_Distance.hpp`: `SPDX-License-Identifier: BSD-3-Clause` (permissive)
  - `src/spatial/ArborX_LinearBVH.hpp`: `SPDX-License-Identifier: BSD-3-Clause` (permissive)
- **PR Base Branch:** `master` | **Formatter:** `clang-format` | **C++ Standard:** C++20 (`Kokkos >= 4.5`)

## 2. Target Kernels & Numerical Contract
| Kernel | Upstream File | Regime | Contract | Workload (`N = 65536`) |
|---|---|---|---|---|
| `morton32_3d` | `ArborX_MortonCode.hpp` (`expandBitsBy<2>` + `morton32`) | **Regime A** | Exact `u32` bit-identity (`0` LSB drift) | 65,536 3D points `[0,1)^3` -> 30-bit Z-order `u32` |
| `morton64_3d` | `ArborX_MortonCode.hpp` (`expandBitsBy<2>` + `morton64`) | **Regime A** | Exact `u64` bit-identity (`0` LSB drift) | 65,536 3D points `[0,1)^3` -> 63-bit Z-order `u64` |
| `point_box_dist_f32` | `ArborX_Distance.hpp` (`distance(Point, Box)` with `Kokkos::fma`) | **Regime B** | Bit-exact `0 ULP` scalar≡`f32x8` FMA | 65,536 3D point-to-AABB distances (`f32`) |

## 3. Execution Matrix & Stack Budget
- **Native:** x86-64 Linux (AMD Ryzen 9 7900X3D, GCC 16.2.1, Clang 23.1.5, Zig 0.17.1)
- **Role of Rattle:** 0-axiom `#![total]` proved x86-64 AVX2 kernels (`libarborx_rattle.so`) verifying bit-exact Morton interleaving & FMA point-box distance; integrated with Zokkos `src/ecosystem/arborx.zig` + `libzokkos.so`.
- **Stack Budget:** `<= 256 B` static frame per kernel (`0` dynamic stack allocations).
