/****************************************************************************
 * Copyright (c) 2025, ArborX authors                                       *
 * All rights reserved.                                                     *
 *                                                                          *
 * This file is part of the ArborX library. ArborX is                       *
 * distributed under a BSD 3-clause license. For the licensing terms see    *
 * the LICENSE file in the top-level directory.                             *
 *                                                                          *
 * SPDX-License-Identifier: BSD-3-Clause                                    *
 ****************************************************************************/
#ifndef ARBORX_DETAILS_GEOMETRY_DISTANCE_HPP
#define ARBORX_DETAILS_GEOMETRY_DISTANCE_HPP

#include "ArborX_Equals.hpp"
#include <ArborX_Box.hpp>
#include <ArborX_GeometryTraits.hpp>
#include <ArborX_Point.hpp>
#include <ArborX_Segment.hpp>
#include <ArborX_Tetrahedron.hpp>
#include <ArborX_Triangle.hpp>
#include <algorithms/ArborX_ClosestPoint.hpp>
#include <algorithms/ArborX_ReverseDispatch.hpp>
#include <kokkos_ext/ArborX_KokkosExtArithmeticTraits.hpp>
#include <misc/ArborX_Vector.hpp>

#include <Kokkos_Array.hpp>
#include <Kokkos_Clamp.hpp>
#include <Kokkos_MathematicalFunctions.hpp>
#include <Kokkos_MinMax.hpp>

#include <type_traits>

namespace ArborX
{
namespace Details::Dispatch
{
template <typename Tag1, typename Tag2, typename Geometry1, typename Geometry2>
struct distance;

template <typename Tag1, typename Tag2, typename Geometry1, typename Geometry2>
struct distanceSquared
{};
} // namespace Details::Dispatch

namespace Details
{
// A geometry tag selects the Euclidean implementation, but an adapted
// geometry can override distance through argument-dependent lookup.
template <typename Geometry>
inline constexpr bool is_builtin_distance_geometry_v = false;
template <int DIM, typename T>
inline constexpr bool is_builtin_distance_geometry_v<Point<DIM, T>> =
    std::is_arithmetic_v<T>;
template <int DIM, typename T>
inline constexpr bool is_builtin_distance_geometry_v<Box<DIM, T>> =
    std::is_arithmetic_v<T>;
template <int DIM, typename T>
inline constexpr bool is_builtin_distance_geometry_v<Triangle<DIM, T>> =
    std::is_arithmetic_v<T>;
template <int DIM, typename T>
inline constexpr bool
    is_builtin_distance_geometry_v<Experimental::Segment<DIM, T>> =
        std::is_arithmetic_v<T>;
template <typename T>
inline constexpr bool
    is_builtin_distance_geometry_v<ExperimentalHyperGeometry::Tetrahedron<T>> =
        std::is_arithmetic_v<T>;

template <typename Geometry1, typename Geometry2>
concept HasDistanceSquared =
    Dispatch::CanApply<
        Dispatch::distanceSquared<
            GeometryTraits::tag_t<Geometry1>, GeometryTraits::tag_t<Geometry2>,
            std::remove_cvref_t<Geometry1>, std::remove_cvref_t<Geometry2>>,
        std::remove_cvref_t<Geometry1>, std::remove_cvref_t<Geometry2>> ||
    (!std::same_as<std::remove_cvref_t<Geometry1>,
                   std::remove_cvref_t<Geometry2>> &&
     Dispatch::CanApply<
         Dispatch::distanceSquared<
             GeometryTraits::tag_t<Geometry2>, GeometryTraits::tag_t<Geometry1>,
             std::remove_cvref_t<Geometry2>, std::remove_cvref_t<Geometry1>>,
         std::remove_cvref_t<Geometry2>, std::remove_cvref_t<Geometry1>>);

template <typename Geometry1, typename Geometry2>
concept HasBuiltinDistanceSquared = is_builtin_distance_geometry_v<Geometry1> &&
                                    is_builtin_distance_geometry_v<Geometry2> &&
                                    HasDistanceSquared<Geometry1, Geometry2>;

template <typename Geometry1, typename Geometry2>
  requires HasDistanceSquared<Geometry1, Geometry2>
KOKKOS_INLINE_FUNCTION auto distanceSquared(Geometry1 const &geometry1,
                                            Geometry2 const &geometry2)
{
  static_assert(GeometryTraits::dimension_v<Geometry1> ==
                GeometryTraits::dimension_v<Geometry2>);
  return Dispatch::DoApply<
      Dispatch::distanceSquared, GeometryTraits::tag_t<Geometry1>,
      GeometryTraits::tag_t<Geometry2>, Geometry1, Geometry2>::apply(geometry1,
                                                                     geometry2);
}
} // namespace Details

template <typename Geometry1, typename Geometry2>
KOKKOS_INLINE_FUNCTION auto distance(Geometry1 const &geometry1,
                                     Geometry2 const &geometry2)
{
  static_assert(GeometryTraits::dimension_v<Geometry1> ==
                GeometryTraits::dimension_v<Geometry2>);
  return Details::Dispatch::DoApply<
      Details::Dispatch::distance, GeometryTraits::tag_t<Geometry1>,
      GeometryTraits::tag_t<Geometry2>, Geometry1, Geometry2>::apply(geometry1,
                                                                     geometry2);
}

namespace Details
{
// Equivalent to `::ArborX::distance(geometry1, geometry2) <= radius`, avoiding
// `Kokkos::sqrt` outside the 1-ULP boundary band around `radius * radius`.
template <typename Geometry1, typename Geometry2, typename Radius>
KOKKOS_INLINE_FUNCTION bool distanceLessEqual(Geometry1 const &geometry1,
                                              Geometry2 const &geometry2,
                                              Radius const &radius)
{
  if constexpr (HasBuiltinDistanceSquared<Geometry1, Geometry2>)
  {
    using Coordinate = decltype(Details::distanceSquared(geometry1, geometry2));
    // Keep the original comparison when the radius has a different type.
    // Narrowing it can turn a near miss into an intersection.
    if constexpr (std::is_floating_point_v<Coordinate> &&
                  std::same_as<Coordinate, Radius>)
    {
      if (!(radius >= 0)) [[unlikely]]
        return false;

      constexpr auto eps =
          KokkosExt::ArithmeticTraits::epsilon<Coordinate>::value;
      constexpr auto min_normal =
          KokkosExt::ArithmeticTraits::norm_min<Coordinate>::value;
      constexpr auto inf =
          KokkosExt::ArithmeticTraits::infinity<Coordinate>::value;

      auto const r_sq = radius * radius;
      auto const d_sq = Details::distanceSquared(geometry1, geometry2);
      // Fast reject: guaranteed sqrt(d_sq) > r (also rejects d_sq == +inf when
      // r_sq * (1 + 2 * eps) is finite).
      if (d_sq > r_sq * (static_cast<Coordinate>(1) +
                         static_cast<Coordinate>(2) * eps))
        return false;
      // Fast accept: guaranteed sqrt(d_sq) <= r when r_sq is normal and finite
      // (or d_sq == 0).
      if (d_sq <= r_sq)
      {
        if ((r_sq >= min_normal && r_sq < inf) || d_sq == 0) [[likely]]
          return true;
      }

      // Exact fallback for the 1-ULP band around r^2, subnormal/overflowing
      // r^2, or NaN d_sq.
      return Kokkos::sqrt(d_sq) <= radius;
    }
  }
  return ::ArborX::distance(geometry1, geometry2) <= radius;
}
} // namespace Details

namespace Details::Dispatch
{

using namespace GeometryTraits;

// distance point-point
template <typename Point1, typename Point2>
struct distanceSquared<PointTag, PointTag, Point1, Point2>
{
  KOKKOS_FUNCTION static auto apply(Point1 const &a, Point2 const &b)
  {
    constexpr int DIM = dimension_v<Point1>;
    // Points may have different coordinate types. Try using implicit
    // conversion to get the best one.
    using Coordinate = decltype(b[0] - a[0]);
    Coordinate distance_squared = 0;
    for (int d = 0; d < DIM; ++d)
    {
      auto tmp = b[d] - a[d];
      if constexpr (std::is_floating_point_v<Coordinate>)
      {
        // Inlining and optimization can otherwise contract multiply-adds
        // differently at different call sites, changing the rounding.
        // Consistent rounding is critical for some algorithms, e.g., MST.
        distance_squared = Kokkos::fma(tmp, tmp, distance_squared);
      }
      else
      {
        // Kokkos::fma does not support all coordinate types, e.g., half types,
        // so preserve the original arithmetic for those types.
        distance_squared += tmp * tmp;
      }
    }
    return distance_squared;
  }
};

template <typename Point1, typename Point2>
struct distance<PointTag, PointTag, Point1, Point2>
{
  KOKKOS_FUNCTION static auto apply(Point1 const &a, Point2 const &b)
  {
    return Kokkos::sqrt(Details::distanceSquared(a, b));
  }
};

// distance point-box
template <typename Point, typename Box>
struct distanceSquared<PointTag, BoxTag, Point, Box>
{
  KOKKOS_FUNCTION static auto apply(Point const &point, Box const &box)
  {
    return Details::distanceSquared(point,
                                    Experimental::closestPoint(point, box));
  }
};

template <typename Point, typename Box>
struct distance<PointTag, BoxTag, Point, Box>
{
  KOKKOS_FUNCTION static auto apply(Point const &point, Box const &box)
  {
    return Kokkos::sqrt(Details::distanceSquared(point, box));
  }
};

// distance point-sphere
template <typename Point, typename Sphere>
struct distance<PointTag, SphereTag, Point, Sphere>
{
  KOKKOS_FUNCTION static auto apply(Point const &point, Sphere const &sphere)
  {
    using Kokkos::max;
    using Coordinate = GeometryTraits::coordinate_type_t<Sphere>;
    return max(::ArborX::distance(point, sphere.centroid()) - sphere.radius(),
               (Coordinate)0);
  }
};

// distance sphere-sphere
template <typename Sphere1, typename Sphere2>
struct distance<SphereTag, SphereTag, Sphere1, Sphere2>
{
  KOKKOS_FUNCTION static auto apply(Sphere1 const &sphere1,
                                    Sphere2 const &sphere2)
  {
    using Coordinate = coordinate_type_t<Sphere1>;
    return Kokkos::max(
        ::ArborX::distance(sphere1.centroid(), sphere2.centroid()) -
            sphere1.radius() - sphere2.radius(),
        (Coordinate)0);
  }
};

// distance point-triangle
template <typename Point, typename Triangle>
struct distanceSquared<PointTag, TriangleTag, Point, Triangle>
{
  static constexpr int DIM = dimension_v<Point>;
  using Coordinate = coordinate_type_t<Triangle>;

  static_assert(DIM == 2 || DIM == 3);

  KOKKOS_FUNCTION static auto apply(Point const &p, Triangle const &triangle)
  {
    return Details::distanceSquared(p, Experimental::closestPoint(p, triangle));
  }
};

template <typename Point, typename Triangle>
struct distance<PointTag, TriangleTag, Point, Triangle>
{
  static constexpr int DIM = dimension_v<Point>;
  using Coordinate = coordinate_type_t<Triangle>;

  static_assert(DIM == 2 || DIM == 3);

  KOKKOS_FUNCTION static auto apply(Point const &p, Triangle const &triangle)
  {
    return Kokkos::sqrt(Details::distanceSquared(p, triangle));
  }
};

// distance point-tetrahedron
template <typename Point, typename Tetrahedron>
struct distanceSquared<PointTag, TetrahedronTag, Point, Tetrahedron>
{
  static constexpr int DIM = dimension_v<Point>;
  using Coordinate = coordinate_type_t<Tetrahedron>;

  KOKKOS_FUNCTION static auto apply(Point const &point, Tetrahedron const &tet)
  {
    static_assert(GeometryTraits::dimension_v<Point> == 3);

    constexpr int N = 4;
    Kokkos::Array<decltype(tet.a), N> v = {tet.a, tet.b, tet.c, tet.d};

    // For every plane check that the vertex lies within the same halfspace as
    // the other tetrahedron vertex (similar to the current intersects
    // algorithm). If not, compute the squared distance to the corresponding
    // triangle.
    Coordinate min_distance_squared = 0;
    bool inside = true;
    for (int j = 0; j < N; ++j)
    {
      auto normal = (v[(j + 1) % N] - v[j]).cross(v[(j + 2) % N] - v[j]);

      bool same_half_space =
          (normal.dot(v[(j + 3) % N] - v[j]) * normal.dot(point - v[j]) >= 0);
      if (!same_half_space)
      {
        auto const d_sq = Details::distanceSquared(
            point, Triangle{v[j], v[(j + 1) % N], v[(j + 2) % N]});
        min_distance_squared =
            inside ? d_sq : Kokkos::min(min_distance_squared, d_sq);
        inside = false;
      }
    }
    return min_distance_squared;
  }
};

template <typename Point, typename Tetrahedron>
struct distance<PointTag, TetrahedronTag, Point, Tetrahedron>
{
  static constexpr int DIM = dimension_v<Point>;
  using Coordinate = coordinate_type_t<Tetrahedron>;

  KOKKOS_FUNCTION static auto apply(Point const &point, Tetrahedron const &tet)
  {
    return Kokkos::sqrt(Details::distanceSquared(point, tet));
  }
};

// distance box-box
template <typename Box1, typename Box2>
struct distanceSquared<BoxTag, BoxTag, Box1, Box2>
{
  KOKKOS_FUNCTION static auto apply(Box1 const &box_a, Box2 const &box_b)
  {
    constexpr int DIM = dimension_v<Box1>;
    // Boxes may have different coordinate types. Try using implicit
    // conversion to get the best one.
    using Coordinate = decltype(box_b.minCorner()[0] - box_a.minCorner()[0]);
    Coordinate distance_squared = 0;
    for (int d = 0; d < DIM; ++d)
    {
      auto const a_min = box_a.minCorner()[d];
      auto const a_max = box_a.maxCorner()[d];
      auto const b_min = box_b.minCorner()[d];
      auto const b_max = box_b.maxCorner()[d];
      if (a_min > b_max)
      {
        auto const delta = a_min - b_max;
        distance_squared += delta * delta;
      }
      else if (b_min > a_max)
      {
        auto const delta = b_min - a_max;
        distance_squared += delta * delta;
      }
      else
      {
        // The boxes overlap on this axis: distance along this axis is zero.
      }
    }
    return distance_squared;
  }
};

template <typename Box1, typename Box2>
struct distance<BoxTag, BoxTag, Box1, Box2>
{
  KOKKOS_FUNCTION static auto apply(Box1 const &box_a, Box2 const &box_b)
  {
    return Kokkos::sqrt(Details::distanceSquared(box_a, box_b));
  }
};

// distance sphere-box
template <typename Sphere, typename Box>
struct distance<SphereTag, BoxTag, Sphere, Box>
{
  KOKKOS_FUNCTION static auto apply(Sphere const &sphere, Box const &box)
  {
    using Kokkos::max;
    using Coordinate = GeometryTraits::coordinate_type_t<Sphere>;

    auto distance_center_box = ::ArborX::distance(sphere.centroid(), box);
    return max(distance_center_box - sphere.radius(), (Coordinate)0);
  }
};

template <typename Point, typename Segment>
struct distanceSquared<PointTag, SegmentTag, Point, Segment>
{
  KOKKOS_FUNCTION static auto apply(Point const &point, Segment const &segment)
  {
    return Details::distanceSquared(point,
                                    Experimental::closestPoint(point, segment));
  }
};

template <typename Point, typename Segment>
struct distance<PointTag, SegmentTag, Point, Segment>
{
  KOKKOS_FUNCTION static auto apply(Point const &point, Segment const &segment)
  {
    return Kokkos::sqrt(Details::distanceSquared(point, segment));
  }
};

} // namespace Details::Dispatch

} // namespace ArborX

#endif
