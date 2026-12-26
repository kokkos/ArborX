// SPDX-License-Identifier: BSD-3-Clause
// Direct C++ FFI parity & pinned CPU-0 benchmark harness for libarborx_rattle.so

#include "arborx_rattle.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <string>
#include <vector>

#ifdef __linux__
#include <sched.h>
#endif

namespace {

void pin_cpu0() {
#ifdef __linux__
  cpu_set_t cpuset;
  CPU_ZERO(&cpuset);
  CPU_SET(0, &cpuset);
  if (sched_setaffinity(0, sizeof(cpuset), &cpuset) != 0) {
    std::fprintf(stderr, "WARNING: sched_setaffinity(CPU0) failed\n");
  }
#endif
}

template <typename T>
std::vector<T> load_bin(const std::string& path) {
  std::ifstream f(path, std::ios::binary | std::ios::ate);
  if (!f) {
    std::fprintf(stderr, "Failed to open %s\n", path.c_str());
    std::exit(1);
  }
  const std::streamoff pos = f.tellg();
  if (pos < 0) {
    std::fprintf(stderr, "Failed to stat %s\n", path.c_str());
    std::exit(1);
  }
  const size_t sz = static_cast<size_t>(pos);
  if (sz % sizeof(T) != 0) {
    std::fprintf(stderr, "File %s size %zu not a multiple of %zu\n",
                 path.c_str(), sz, sizeof(T));
    std::exit(1);
  }
  f.seekg(0);
  std::vector<T> v(sz / sizeof(T));
  if (sz > 0 && !f.read(reinterpret_cast<char*>(v.data()), static_cast<std::streamsize>(sz))) {
    std::fprintf(stderr, "Failed to read %s\n", path.c_str());
    std::exit(1);
  }
  return v;
}

template <typename T>
size_t count_bit_diffs_int(const std::vector<T>& a, const std::vector<T>& b) {
  if (a.size() != b.size()) return std::max(a.size(), b.size());
  size_t diffs = 0;
  for (size_t i = 0; i < a.size(); ++i) {
    if (a[i] != b[i]) ++diffs;
  }
  return diffs;
}

struct FpStats {
  size_t bit_diffs;
  double max_abs;
};

FpStats compare_f32(const std::vector<float>& a, const std::vector<float>& b) {
  if (a.size() != b.size()) {
    return {std::max(a.size(), b.size()), INFINITY};
  }
  size_t diffs = 0;
  double max_abs = 0.0;
  for (size_t i = 0; i < a.size(); ++i) {
    uint32_t ua = 0;
    uint32_t ub = 0;
    std::memcpy(&ua, &a[i], sizeof(ua));
    std::memcpy(&ub, &b[i], sizeof(ub));
    if (ua != ub) ++diffs;
    const double d = std::fabs(static_cast<double>(a[i]) - static_cast<double>(b[i]));
    if (d > max_abs || std::isnan(d)) max_abs = d;
  }
  return {diffs, max_abs};
}

template <typename Fn>
double bench_median_ns_per_elem(Fn&& fn, size_t n, int warmup, int rounds) {
  for (int w = 0; w < warmup; ++w) fn();
  std::vector<double> t;
  t.reserve(static_cast<size_t>(rounds));
  for (int r = 0; r < rounds; ++r) {
    const auto t0 = std::chrono::steady_clock::now();
    fn();
    const auto t1 = std::chrono::steady_clock::now();
    t.push_back(std::chrono::duration<double, std::nano>(t1 - t0).count() / static_cast<double>(n));
  }
  std::sort(t.begin(), t.end());
  return t[t.size() / 2];
}

void require_size(const char* name, size_t got, size_t expected) {
  if (got != expected) {
    std::fprintf(stderr, "Size mismatch for %s: got %zu, expected %zu\n", name, got, expected);
    std::exit(1);
  }
}

}  // namespace

int main(int argc, char** argv) {
  std::string oracle_dir = "oracle";
  int rounds = 25;
  for (int i = 1; i < argc; ++i) {
    if (std::strcmp(argv[i], "--oracle-dir") == 0 && i + 1 < argc) {
      oracle_dir = argv[++i];
    } else if (std::strcmp(argv[i], "--rounds") == 0 && i + 1 < argc) {
      rounds = std::atoi(argv[++i]);
      if (rounds < 1) rounds = 1;
    }
  }

  pin_cpu0();

  // Load frozen oracle inputs and references matching oracle/gen_oracle.cpp
  const auto x32 = load_bin<uint32_t>(oracle_dir + "/in_x32.bin");
  const auto y32 = load_bin<uint32_t>(oracle_dir + "/in_y32.bin");
  const auto z32 = load_bin<uint32_t>(oracle_dir + "/in_z32.bin");
  const auto ref_m32 = load_bin<uint32_t>(oracle_dir + "/ref_morton32.bin");

  const auto x64 = load_bin<uint64_t>(oracle_dir + "/in_x64.bin");
  const auto y64 = load_bin<uint64_t>(oracle_dir + "/in_y64.bin");
  const auto z64 = load_bin<uint64_t>(oracle_dir + "/in_z64.bin");
  const auto ref_m64 = load_bin<uint64_t>(oracle_dir + "/ref_morton64.bin");

  const auto px = load_bin<float>(oracle_dir + "/in_px.bin");
  const auto py = load_bin<float>(oracle_dir + "/in_py.bin");
  const auto pz = load_bin<float>(oracle_dir + "/in_pz.bin");
  const auto bmin_x = load_bin<float>(oracle_dir + "/in_bmin_x.bin");
  const auto bmin_y = load_bin<float>(oracle_dir + "/in_bmin_y.bin");
  const auto bmin_z = load_bin<float>(oracle_dir + "/in_bmin_z.bin");
  const auto bmax_x = load_bin<float>(oracle_dir + "/in_bmax_x.bin");
  const auto bmax_y = load_bin<float>(oracle_dir + "/in_bmax_y.bin");
  const auto bmax_z = load_bin<float>(oracle_dir + "/in_bmax_z.bin");
  const auto ref_dist = load_bin<float>(oracle_dir + "/ref_point_box_dist_f32.bin");

  const size_t N32 = ref_m32.size();
  require_size("in_x32.bin", x32.size(), N32);
  require_size("in_y32.bin", y32.size(), N32);
  require_size("in_z32.bin", z32.size(), N32);

  const size_t N64 = ref_m64.size();
  require_size("in_x64.bin", x64.size(), N64);
  require_size("in_y64.bin", y64.size(), N64);
  require_size("in_z64.bin", z64.size(), N64);

  const size_t ND = ref_dist.size();
  require_size("in_px.bin", px.size(), ND);
  require_size("in_py.bin", py.size(), ND);
  require_size("in_pz.bin", pz.size(), ND);
  require_size("in_bmin_x.bin", bmin_x.size(), ND);
  require_size("in_bmin_y.bin", bmin_y.size(), ND);
  require_size("in_bmin_z.bin", bmin_z.size(), ND);
  require_size("in_bmax_x.bin", bmax_x.size(), ND);
  require_size("in_bmax_y.bin", bmax_y.size(), ND);
  require_size("in_bmax_z.bin", bmax_z.size(), ND);

  std::vector<uint32_t> b_m32(N32, 0), o_m32(N32, 0);
  std::vector<uint64_t> b_m64(N64, 0), o_m64(N64, 0);
  std::vector<float> b_dist(ND, 0.0f), o_dist(ND, 0.0f);

  int fails = 0;

  // 1. morton32 (Regime A exact u32)
  arborx_rattle_morton32_base(x32.data(), N32, y32.data(), N32, z32.data(), N32, b_m32.data(), N32);
  arborx_rattle_morton32_opt(x32.data(), N32, y32.data(), N32, z32.data(), N32, o_m32.data(), N32);
  const size_t m32_bd_b = count_bit_diffs_int(b_m32, ref_m32);
  const size_t m32_bd_o = count_bit_diffs_int(o_m32, ref_m32);
  const size_t m32_bd_bo = count_bit_diffs_int(b_m32, o_m32);
  const bool m32_ok = (m32_bd_b == 0 && m32_bd_o == 0 && m32_bd_bo == 0);
  std::printf("PARITY %-24s : %s (bit_diffs: base=%zu opt=%zu base_vs_opt=%zu)\n",
              "morton32", m32_ok ? "PASS" : "FAIL", m32_bd_b, m32_bd_o, m32_bd_bo);
  if (!m32_ok) ++fails;

  // 2. morton64 (Regime A exact u64)
  arborx_rattle_morton64_base(x64.data(), N64, y64.data(), N64, z64.data(), N64, b_m64.data(), N64);
  arborx_rattle_morton64_opt(x64.data(), N64, y64.data(), N64, z64.data(), N64, o_m64.data(), N64);
  const size_t m64_bd_b = count_bit_diffs_int(b_m64, ref_m64);
  const size_t m64_bd_o = count_bit_diffs_int(o_m64, ref_m64);
  const size_t m64_bd_bo = count_bit_diffs_int(b_m64, o_m64);
  const bool m64_ok = (m64_bd_b == 0 && m64_bd_o == 0 && m64_bd_bo == 0);
  std::printf("PARITY %-24s : %s (bit_diffs: base=%zu opt=%zu base_vs_opt=%zu)\n",
              "morton64", m64_ok ? "PASS" : "FAIL", m64_bd_b, m64_bd_o, m64_bd_bo);
  if (!m64_ok) ++fails;

  // 3. point_box_dist_f32 (Regime B bit-exact FMA f32)
  arborx_rattle_point_box_dist_f32_base(
      px.data(), ND, py.data(), ND, pz.data(), ND,
      bmin_x.data(), ND, bmin_y.data(), ND, bmin_z.data(), ND,
      bmax_x.data(), ND, bmax_y.data(), ND, bmax_z.data(), ND,
      b_dist.data(), ND);
  arborx_rattle_point_box_dist_f32_opt(
      px.data(), ND, py.data(), ND, pz.data(), ND,
      bmin_x.data(), ND, bmin_y.data(), ND, bmin_z.data(), ND,
      bmax_x.data(), ND, bmax_y.data(), ND, bmax_z.data(), ND,
      o_dist.data(), ND);
  const FpStats d_b = compare_f32(b_dist, ref_dist);
  const FpStats d_o = compare_f32(o_dist, ref_dist);
  const FpStats d_bo = compare_f32(b_dist, o_dist);
  const bool d_ok = (d_b.bit_diffs == 0 && d_o.bit_diffs == 0 && d_bo.bit_diffs == 0);
  std::printf("PARITY %-24s : %s (bit_diffs: base=%zu opt=%zu base_vs_opt=%zu; max_abs: base=%.3e opt=%.3e)\n",
              "point_box_dist_f32", d_ok ? "PASS" : "FAIL",
              d_b.bit_diffs, d_o.bit_diffs, d_bo.bit_diffs, d_b.max_abs, d_o.max_abs);
  if (!d_ok) ++fails;

  if (fails != 0) {
    std::fprintf(stderr, "FAILED %d parity checks!\n", fails);
    return 1;
  }

  std::printf("\n=== ArborX Rattle FFI Pinned Benchmarks (libarborx_rattle.so, CPU0, rounds=%d) ===\n", rounds);
  auto report = [](const char* name, size_t n, double ns_b, double ns_o) {
    std::printf("BENCH  %-24s : N=%zu  base=%7.4f  opt=%7.4f ns/elem  (base/opt=%5.2fx)\n",
                name, n, ns_b, ns_o, ns_b / ns_o);
  };

  report("morton32", N32,
         bench_median_ns_per_elem([&]() {
           arborx_rattle_morton32_base(x32.data(), N32, y32.data(), N32, z32.data(), N32, b_m32.data(), N32);
         }, N32, 5, rounds),
         bench_median_ns_per_elem([&]() {
           arborx_rattle_morton32_opt(x32.data(), N32, y32.data(), N32, z32.data(), N32, o_m32.data(), N32);
         }, N32, 5, rounds));

  report("morton64", N64,
         bench_median_ns_per_elem([&]() {
           arborx_rattle_morton64_base(x64.data(), N64, y64.data(), N64, z64.data(), N64, b_m64.data(), N64);
         }, N64, 5, rounds),
         bench_median_ns_per_elem([&]() {
           arborx_rattle_morton64_opt(x64.data(), N64, y64.data(), N64, z64.data(), N64, o_m64.data(), N64);
         }, N64, 5, rounds));

  report("point_box_dist_f32", ND,
         bench_median_ns_per_elem([&]() {
           arborx_rattle_point_box_dist_f32_base(
               px.data(), ND, py.data(), ND, pz.data(), ND,
               bmin_x.data(), ND, bmin_y.data(), ND, bmin_z.data(), ND,
               bmax_x.data(), ND, bmax_y.data(), ND, bmax_z.data(), ND,
               b_dist.data(), ND);
         }, ND, 5, rounds),
         bench_median_ns_per_elem([&]() {
           arborx_rattle_point_box_dist_f32_opt(
               px.data(), ND, py.data(), ND, pz.data(), ND,
               bmin_x.data(), ND, bmin_y.data(), ND, bmin_z.data(), ND,
               bmax_x.data(), ND, bmax_y.data(), ND, bmax_z.data(), ND,
               o_dist.data(), ND);
         }, ND, 5, rounds));

  std::printf("ALL ARBORX RATTLE FFI PARITY CHECKS PASSED (0 bit diffs)\n");
  return 0;
}
