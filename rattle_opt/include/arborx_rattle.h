// SPDX-License-Identifier: BSD-3-Clause
#ifndef ARBORX_RATTLE_H
#define ARBORX_RATTLE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

void arborx_rattle_morton32_base(const uint32_t* x, size_t x_len,
                                 const uint32_t* y, size_t y_len,
                                 const uint32_t* z, size_t z_len,
                                 uint32_t* out, size_t out_len);
void arborx_rattle_morton32_opt(const uint32_t* x, size_t x_len,
                                const uint32_t* y, size_t y_len,
                                const uint32_t* z, size_t z_len,
                                uint32_t* out, size_t out_len);

void arborx_rattle_morton64_base(const uint64_t* x, size_t x_len,
                                 const uint64_t* y, size_t y_len,
                                 const uint64_t* z, size_t z_len,
                                 uint64_t* out, size_t out_len);
void arborx_rattle_morton64_opt(const uint64_t* x, size_t x_len,
                                const uint64_t* y, size_t y_len,
                                const uint64_t* z, size_t z_len,
                                uint64_t* out, size_t out_len);

void arborx_rattle_point_box_dist_f32_base(
    const float* px, size_t px_len, const float* py, size_t py_len, const float* pz, size_t pz_len,
    const float* bmin_x, size_t bmin_x_len, const float* bmin_y, size_t bmin_y_len, const float* bmin_z, size_t bmin_z_len,
    const float* bmax_x, size_t bmax_x_len, const float* bmax_y, size_t bmax_y_len, const float* bmax_z, size_t bmax_z_len,
    float* out, size_t out_len);

void arborx_rattle_point_box_dist_f32_opt(
    const float* px, size_t px_len, const float* py, size_t py_len, const float* pz, size_t pz_len,
    const float* bmin_x, size_t bmin_x_len, const float* bmin_y, size_t bmin_y_len, const float* bmin_z, size_t bmin_z_len,
    const float* bmax_x, size_t bmax_x_len, const float* bmax_y, size_t bmax_y_len, const float* bmax_z, size_t bmax_z_len,
    float* out, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif
