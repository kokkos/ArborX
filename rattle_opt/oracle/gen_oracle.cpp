// SPDX-License-Identifier: BSD-3-Clause
// Upstream ArborX oracle generator matching src/spatial/detail/ArborX_MortonCode.hpp
// and src/geometry/algorithms/ArborX_Distance.hpp bit-for-bit.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

static inline uint32_t expandBitsBy2_u32(uint32_t x) {
  x &= 0x000003ffu;
  x = (x ^ (x << 16)) & 0xff0000ffu;
  x = (x ^ (x << 8)) & 0x0300f00fu;
  x = (x ^ (x << 4)) & 0x030c30c3u;
  x = (x ^ (x << 2)) & 0x09249249u;
  return x;
}

static inline uint64_t expandBitsBy2_u64(uint64_t x) {
  x &= 0x1fffffllu;
  x = (x | (x << 32)) & 0x1f00000000ffffllu;
  x = (x | (x << 16)) & 0x1f0000ff0000ffllu;
  x = (x | (x << 8)) & 0x100f00f00f00f00fllu;
  x = (x | (x << 4)) & 0x10c30c30c30c30c3llu;
  x = (x | (x << 2)) & 0x1249249249249249llu;
  return x;
}

__attribute__((noinline))
static void arborx_morton32_batch(const uint32_t* x, const uint32_t* y, const uint32_t* z,
                                  uint32_t* out, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    out[i] = (expandBitsBy2_u32(x[i]) << 2) | (expandBitsBy2_u32(y[i]) << 1) |
             expandBitsBy2_u32(z[i]);
  }
}

__attribute__((noinline))
static void arborx_morton64_batch(const uint64_t* x, const uint64_t* y, const uint64_t* z,
                                  uint64_t* out, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    out[i] = (expandBitsBy2_u64(x[i]) << 2) | (expandBitsBy2_u64(y[i]) << 1) |
             expandBitsBy2_u64(z[i]);
  }
}

__attribute__((noinline))
static void arborx_point_box_dist_f32_batch(const float* px, const float* py, const float* pz,
                                            const float* bmin_x, const float* bmin_y, const float* bmin_z,
                                            const float* bmax_x, const float* bmax_y, const float* bmax_z,
                                            float* out, size_t n) {
  for (size_t i = 0; i < n; ++i) {
    float cx = std::clamp(px[i], bmin_x[i], bmax_x[i]);
    float cy = std::clamp(py[i], bmin_y[i], bmax_y[i]);
    float cz = std::clamp(pz[i], bmin_z[i], bmax_z[i]);
    float dx = cx - px[i];
    float dy = cy - py[i];
    float dz = cz - pz[i];
    float d2 = std::fma(dx, dx, 0.0f);
    d2 = std::fma(dy, dy, d2);
    d2 = std::fma(dz, dz, d2);
    out[i] = std::sqrt(d2);
  }
}

static uint64_t fnv1a(const void* data, size_t bytes) {
  const auto* p = static_cast<const uint8_t*>(data);
  uint64_t h = 14695981039346656037ull;
  for (size_t i = 0; i < bytes; ++i) {
    h ^= p[i];
    h *= 1099511628211ull;
  }
  return h;
}

template <typename T>
static void dump_bin(const std::string& path, const std::vector<T>& v) {
  std::ofstream f(path, std::ios::binary);
  f.write(reinterpret_cast<const char*>(v.data()), v.size() * sizeof(T));
}

template <typename Fn>
static double bench_median_ns(Fn&& fn, size_t n, int rounds = 25) {
  for (int w = 0; w < 5; ++w) fn();
  std::vector<double> t(rounds);
  for (int r = 0; r < rounds; ++r) {
    auto t0 = std::chrono::steady_clock::now();
    fn();
    auto t1 = std::chrono::steady_clock::now();
    t[r] = std::chrono::duration<double, std::nano>(t1 - t0).count() / double(n);
  }
  std::sort(t.begin(), t.end());
  return t[rounds / 2];
}

int main() {
  constexpr size_t N = 65536;
  std::vector<uint32_t> x32(N), y32(N), z32(N), m32(N);
  std::vector<uint64_t> x64(N), y64(N), z64(N), m64(N);
  std::vector<float> px(N), py(N), pz(N), bmin_x(N), bmin_y(N), bmin_z(N), bmax_x(N), bmax_y(N), bmax_z(N), dist(N);

  uint64_t s = 0x9e3779b97f4a7c15ull;
  auto next_u64 = [&]() {
    s ^= s << 13;
    s ^= s >> 7;
    s ^= s << 17;
    return s;
  };
  for (size_t i = 0; i < N; ++i) {
    x32[i] = static_cast<uint32_t>(next_u64() & 0x3ffu);
    y32[i] = static_cast<uint32_t>(next_u64() & 0x3ffu);
    z32[i] = static_cast<uint32_t>(next_u64() & 0x3ffu);
    x64[i] = next_u64() & 0x1fffffull;
    y64[i] = next_u64() & 0x1fffffull;
    z64[i] = next_u64() & 0x1fffffull;
    auto rf = [&]() { return float(int32_t(next_u64() & 0xffffu) - 32768) * 0.001f; };
    px[i] = rf(); py[i] = rf(); pz[i] = rf();
    float ax = rf(), ay = rf(), az = rf();
    float bx = rf(), by = rf(), bz = rf();
    bmin_x[i] = std::min(ax, bx); bmax_x[i] = std::max(ax, bx);
    bmin_y[i] = std::min(ay, by); bmax_y[i] = std::max(ay, by);
    bmin_z[i] = std::min(az, bz); bmax_z[i] = std::max(az, bz);
  }

  double ns_m32 = bench_median_ns([&]() { arborx_morton32_batch(x32.data(), y32.data(), z32.data(), m32.data(), N); }, N);
  double ns_m64 = bench_median_ns([&]() { arborx_morton64_batch(x64.data(), y64.data(), z64.data(), m64.data(), N); }, N);
  double ns_dist = bench_median_ns([&]() {
    arborx_point_box_dist_f32_batch(px.data(), py.data(), pz.data(),
                                    bmin_x.data(), bmin_y.data(), bmin_z.data(),
                                    bmax_x.data(), bmax_y.data(), bmax_z.data(), dist.data(), N);
  }, N);

  dump_bin("in_x32.bin", x32); dump_bin("in_y32.bin", y32); dump_bin("in_z32.bin", z32);
  dump_bin("ref_morton32.bin", m32);
  dump_bin("in_x64.bin", x64); dump_bin("in_y64.bin", y64); dump_bin("in_z64.bin", z64);
  dump_bin("ref_morton64.bin", m64);
  dump_bin("in_px.bin", px); dump_bin("in_py.bin", py); dump_bin("in_pz.bin", pz);
  dump_bin("in_bmin_x.bin", bmin_x); dump_bin("in_bmin_y.bin", bmin_y); dump_bin("in_bmin_z.bin", bmin_z);
  dump_bin("in_bmax_x.bin", bmax_x); dump_bin("in_bmax_y.bin", bmax_y); dump_bin("in_bmax_z.bin", bmax_z);
  dump_bin("ref_point_box_dist_f32.bin", dist);

  std::printf("ArborX oracle (N=%zu, CPU0):\n", N);
  std::printf("  morton32:           %.4f ns/elem  fnv=%016llx\n", ns_m32, (unsigned long long)fnv1a(m32.data(), m32.size()*4));
  std::printf("  morton64:           %.4f ns/elem  fnv=%016llx\n", ns_m64, (unsigned long long)fnv1a(m64.data(), m64.size()*8));
  std::printf("  point_box_dist_f32: %.4f ns/elem  fnv=%016llx\n", ns_dist, (unsigned long long)fnv1a(dist.data(), dist.size()*4));
  return 0;
}
