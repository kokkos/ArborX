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

#ifndef ARBORX_DISTRIBUTED_DBSCAN_HELPERS_HPP
#define ARBORX_DISTRIBUTED_DBSCAN_HELPERS_HPP

#include <ArborX_Box.hpp>
#include <ArborX_LinearBVH.hpp>
#include <algorithms/ArborX_Distance.hpp>
#include <detail/ArborX_Distributor.hpp>
#include <detail/ArborX_Predicates.hpp>
#include <detail/ArborX_TreeConstruction.hpp>
#include <detail/ArborX_UnionFind.hpp>
#include <kokkos_ext/ArborX_KokkosExtKernelStdAlgorithms.hpp>
#include <kokkos_ext/ArborX_KokkosExtStdAlgorithms.hpp>
#include <kokkos_ext/ArborX_KokkosExtViewHelpers.hpp>
#include <misc/ArborX_SortUtils.hpp>

#include <Kokkos_Core.hpp>
#include <Kokkos_Profiling_ScopedRegion.hpp>

#include <cstdint>

#include <mpi.h>

namespace ArborX::Details
{

template <typename Points, typename GhostPoints>
struct UnifiedPoints
{
  Points _points;
  GhostPoints _ghost_points;
};

template <typename Points, typename GhostOffsets, typename GhostIds,
          typename Coordinate>
struct PointsRequiringResolution
{
  Points _points;
  GhostOffsets _ghost_offsets;
  GhostIds _ghost_ids;
  Coordinate _eps;
};

// FIXME_CLANG(Clang<=17): Clang 16 and some Clang 17 based compilers do not
// support aggregate initialization type deduction
// https://github.com/llvm/llvm-project/issues/54050
// Reproducer: https://godbolt.org/z/nEdjb5rP4
#if defined(__clang__) && KOKKOS_COMPILER_CLANG < 17001
template <typename Points, typename GhostPoints>
KOKKOS_DEDUCTION_GUIDE UnifiedPoints(Points, GhostPoints)
    -> UnifiedPoints<Points, GhostPoints>;

template <typename Points, typename GhostOffsets, typename GhostIds,
          typename Coordinate>
KOKKOS_DEDUCTION_GUIDE PointsRequiringResolution(Points, GhostOffsets, GhostIds,
                                                 Coordinate)
    -> PointsRequiringResolution<Points, GhostOffsets, GhostIds, Coordinate>;
#endif

} // namespace ArborX::Details

template <typename Points, typename GhostPoints>
struct ArborX::AccessTraits<ArborX::Details::UnifiedPoints<Points, GhostPoints>>
{
  using Self = ArborX::Details::UnifiedPoints<Points, GhostPoints>;
  using memory_space = typename Points::memory_space;

  static KOKKOS_FUNCTION auto size(Self const &self)
  {
    return self._points.size() + self._ghost_points.size();
  }
  static KOKKOS_FUNCTION auto get(Self const &self, size_t i)
  {
    auto const num_local = self._points.size();
    return (i < num_local ? self._points(i)
                          : self._ghost_points(i - num_local));
  }
};

template <typename Points, typename GhostOffsets, typename GhostIds,
          typename Coordinate>
struct ArborX::AccessTraits<ArborX::Details::PointsRequiringResolution<
    Points, GhostOffsets, GhostIds, Coordinate>>
{
  using Self = ArborX::Details::PointsRequiringResolution<Points, GhostOffsets,
                                                          GhostIds, Coordinate>;
  using memory_space = typename Points::memory_space;

  static KOKKOS_FUNCTION auto size(Self const &self)
  {
    return self._ghost_offsets.size() - 1;
  }
  static KOKKOS_FUNCTION auto get(Self const &self, size_t i)
  {
    auto const id = self._ghost_ids(self._ghost_offsets(i));
    return ArborX::attach(
        ArborX::intersects(ArborX::Sphere(self._points(id), self._eps)), id);
  }
};

namespace ArborX::Details
{

void computeCountsAndOffsets(MPI_Comm comm, std::uint64_t k,
                             std::vector<std::uint64_t> &counts,
                             std::vector<std::uint64_t> &offsets)
{
  Kokkos::Profiling::ScopedRegion guard(
      "ArborX::DistributedDBSCAN::computeRankOffset");

  int comm_size;
  MPI_Comm_size(comm, &comm_size);
  int comm_rank;
  MPI_Comm_rank(comm, &comm_rank);

  counts.resize(comm_size);
  counts[comm_rank] = k;
  // clang-tidy produces a false positive:
  //   buffer type 'unsigned long' does not match MPI datatype 'MPI_UINT64_T'
  // NOLINTNEXTLINE(mpi-type-mismatch)
  MPI_Allgather(MPI_IN_PLACE, 0, MPI_DATATYPE_NULL, counts.data(), 1,
                MPI_UINT64_T, comm);

  offsets.resize(comm_size + 1);
  offsets[0] = 0;
  for (int i = 0; i < comm_size; ++i)
    offsets[i + 1] = counts[i] + offsets[i];
}

template <typename ExecutionSpace, typename GhostIds, typename GhostRanks,
          typename LocalLabels, typename GlobalLabels>
void convertLocalToGlobal(MPI_Comm comm, ExecutionSpace const &space,
                          std::uint64_t n_local, GhostIds const &ghost_ids,
                          GhostRanks const &ghost_ranks,
                          LocalLabels const &local_labels, GlobalLabels &labels)
{
  std::string prefix = "ArborX::DistributedDBSCAN::convertLocalToGlobal";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  using MemorySpace = typename LocalLabels::memory_space;

  int comm_rank;
  MPI_Comm_rank(comm, &comm_rank);

  std::vector<std::uint64_t> counts;
  std::vector<std::uint64_t> offsets;
  computeCountsAndOffsets(comm, n_local, counts, offsets);

  Kokkos::View<std::uint64_t *, MemorySpace> rank_offsets(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                         prefix + "rank_offsets"),
      offsets.size());
  Kokkos::deep_copy(
      space, rank_offsets,
      Kokkos::View<std::uint64_t *, Kokkos::HostSpace, Kokkos::MemoryUnmanaged>(
          offsets.data(), offsets.size()));
  space.fence(prefix + " (host offsets must outlive the asynchronous copy)");

  Kokkos::resize(Kokkos::view_alloc(space, Kokkos::WithoutInitializing), labels,
                 local_labels.size());
  Kokkos::parallel_for(
      prefix + "convert_labels",
      Kokkos::RangePolicy(space, (std::uint64_t)0, local_labels.size()),
      KOKKOS_LAMBDA(std::uint64_t i) {
        auto label = local_labels(i);
        if (label == -1)
        {
          labels(i) = -1;
          return;
        }

        if ((std::uint64_t)label < n_local)
          labels(i) = rank_offsets(comm_rank) + label;
        else
          labels(i) = rank_offsets(ghost_ranks(label - n_local)) +
                      ghost_ids(label - n_local);
      });
}

template <typename ExecutionSpace, typename Points>
auto gatherGlobalBoxes(MPI_Comm comm, ExecutionSpace const &space,
                       Points const &points)
{
  using MemorySpace = typename Points::memory_space;

  using Point = typename Points::value_type;
  constexpr int DIM = GeometryTraits::dimension_v<Point>;
  using Coordinate = GeometryTraits::coordinate_type_t<Point>;
  using Box = Box<DIM, Coordinate>;

  int comm_size;
  MPI_Comm_size(comm, &comm_size);
  int comm_rank;
  MPI_Comm_rank(comm, &comm_rank);

  Box local_box;
  Details::TreeConstruction::calculateBoundingBoxOfTheScene(
      space,
      Details::Indexables{points, Experimental::DefaultIndexableGetter{}},
      local_box);

  Kokkos::View<Box *, MemorySpace> global_boxes(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                         "ArborX::DistributedDBSCAN::rank_boxes"),
      comm_size);
#ifdef ARBORX_ENABLE_GPU_AWARE_MPI
  Kokkos::deep_copy(space, Kokkos::subview(global_boxes, comm_rank), local_box);
  space.fence(
      "ArborX::DistributedDBSCAN (fill on device done before MPI_Allgather)");

  MPI_Allgather(MPI_IN_PLACE, 0, MPI_DATATYPE_NULL,
                static_cast<void *>(global_boxes.data()), sizeof(Box), MPI_BYTE,
                comm);
#else
  Kokkos::DefaultHostExecutionSpace host_exec;
  auto global_boxes_host = Kokkos::create_mirror_view(
      Kokkos::view_alloc(host_exec, Kokkos::WithoutInitializing), global_boxes);
  host_exec.fence();
  global_boxes_host(comm_rank) = local_box;

  MPI_Allgather(MPI_IN_PLACE, 0, MPI_DATATYPE_NULL,
                static_cast<void *>(global_boxes_host.data()), sizeof(Box),
                MPI_BYTE, comm);

  Kokkos::deep_copy(space, global_boxes, global_boxes_host);
  space.fence(
      "ArborX::DistributedDBSCAN (host staging buffer must outlive the copy)");
#endif

  return global_boxes;
}

template <typename ExecutionSpace, typename Points, typename Coordinate,
          typename Offsets, typename RanksTo>
void computeRanksTo(MPI_Comm comm, ExecutionSpace const &space,
                    Points const &points, Coordinate eps, Offsets &offsets,
                    RanksTo &ranks_to)
{
  std::string prefix = "ArborX::DistributedDBSCAN::computeRanksTo";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  using MemorySpace = typename Points::memory_space;

  int comm_size;
  MPI_Comm_size(comm, &comm_size);
  int comm_rank;
  MPI_Comm_rank(comm, &comm_rank);

  auto global_boxes = gatherGlobalBoxes(comm, space, points);
  using Boxes = decltype(global_boxes);
  using Box = typename Boxes::value_type;

  // Filter out: a) local box, and b) boxes that are not close to the local box
  // This changes the local search to neighbor-to-neighbor rather than global,
  // improving weak scaling.
  Kokkos::View<PairValueIndex<Box, int> *, MemorySpace> primitives(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                         prefix + "primitives"),
      comm_size);
  int num_primitives;
  Kokkos::parallel_scan(
      prefix + "filter_out_global_boxes",
      Kokkos::RangePolicy(space, 0, comm_size),
      KOKKOS_LAMBDA(int i, int &update, bool is_final) {
        if (i == comm_rank ||
            distance(global_boxes(i), global_boxes(comm_rank)) > eps)
          return;

        if (is_final)
          primitives(update) = {global_boxes(i), i};
        ++update;
      },
      num_primitives);

  if (num_primitives == 0)
  {
    KokkosExt::reallocWithoutInitializing(space, offsets, points.size() + 1);
    Kokkos::deep_copy(space, offsets, 0);
    KokkosExt::reallocWithoutInitializing(space, ranks_to, 0);
    return;
  }

  Kokkos::resize(space, primitives, num_primitives);
  Kokkos::resize(space, global_boxes, 0); // free space

  BoundingVolumeHierarchy index(space, primitives);
  index.query(space, Experimental::make_intersects(points, eps),
              Experimental::ExtractPairIndexCallback{}, ranks_to, offsets);
}

template <typename ExecutionSpace, typename Points, typename Coordinate,
          typename GhostPoints, typename GhostIds, typename GhostRanks>
void forwardNeighbors(MPI_Comm comm, ExecutionSpace space, Points const &points,
                      Coordinate eps, GhostPoints &ghost_points,
                      GhostIds &ghost_ids, GhostRanks &ghost_ranks)
{
  std::string prefix = "ArborX::DistributedDBSCAN::forwardNeighbors";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  using MemorySpace = typename Points::memory_space;

  using Point = typename Points::value_type;

  int comm_size;
  MPI_Comm_size(comm, &comm_size);
  if (comm_size == 1)
  {
    Kokkos::resize(space, ghost_points, 0);
    Kokkos::resize(space, ghost_ids, 0);
    Kokkos::resize(space, ghost_ranks, 0);
    return;
  }

  Kokkos::View<std::uint64_t *, MemorySpace> offsets(prefix + "offsets", 0);
  Kokkos::View<int *, MemorySpace> ranks_to(prefix + "ranks_to", 0);
  computeRanksTo(comm, space, points, eps, offsets, ranks_to);

  // FIXME: very similar to DistributedTree::forwardQueries
  Distributor<MemorySpace> distributor(comm);

  auto const n_exports = ranks_to.size();
  auto const n_imports = distributor.createFromSends(space, ranks_to);

  if (n_exports == 0 && n_imports == 0)
  {
    Kokkos::resize(space, ghost_points, 0);
    Kokkos::resize(space, ghost_ids, 0);
    Kokkos::resize(space, ghost_ranks, 0);
    return;
  }

  std::uint64_t const n_offset_points =
      (offsets.size() > 0 ? offsets.size() - 1 : 0);

  {
    Kokkos::View<Point *, MemorySpace> export_points(
        Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                           prefix + "::export_points"),
        n_exports);
    if (n_exports > 0)
      Kokkos::parallel_for(
          prefix + "fill_export_points",
          Kokkos::RangePolicy(space, 0, n_offset_points), KOKKOS_LAMBDA(int i) {
            for (auto j = offsets(i); j < offsets(i + 1); ++j)
              export_points(j) = points(i);
          });
    KokkosExt::reallocWithoutInitializing(space, ghost_points, n_imports);
    distributor.doPostsAndWaits(space, export_points, ghost_points);
  }

  {
    Kokkos::View<int *, MemorySpace> export_ids(
        Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                           prefix + "export_ids"),
        n_exports);
    if (n_exports > 0)
      Kokkos::parallel_for(
          prefix + "fill_export_ids",
          Kokkos::RangePolicy(space, 0, n_offset_points), KOKKOS_LAMBDA(int i) {
            for (auto j = offsets(i); j < offsets(i + 1); ++j)
              export_ids(j) = i;
          });
    KokkosExt::reallocWithoutInitializing(space, ghost_ids, n_imports);
    distributor.doPostsAndWaits(space, export_ids, ghost_ids);
  }

  {
    int comm_rank;
    MPI_Comm_rank(comm, &comm_rank);

    Kokkos::View<int *, MemorySpace> export_ranks(
        Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                           prefix + "export_ranks"),
        n_exports);
    if (n_exports > 0)
      Kokkos::deep_copy(space, export_ranks, comm_rank);
    KokkosExt::reallocWithoutInitializing(space, ghost_ranks, n_imports);
    distributor.doPostsAndWaits(space, export_ranks, ghost_ranks);
  }
}

// FIXME: similar to DistributedTree::communicateResultsBack
template <typename ExecutionSpace, typename Ranks, typename Ids,
          typename Labels>
void communicateNeighborDataBack(MPI_Comm comm, ExecutionSpace space,
                                 Ranks const &ranks, Ids &ids, Labels &labels)
{
  std::string prefix = "ArborX::DistributedDBSCAN::communicateNeighborDataBack";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  using MemorySpace = typename Labels::memory_space;

  // We are assuming here that if the same rank is related to multiple batches
  // these batches appear consecutively. Hence, no reordering is necessary.
  Distributor<MemorySpace> distributor(comm);
  std::uint64_t const n_imports = distributor.createFromSends(space, ranks);

  {
    Kokkos::View<int *, MemorySpace> import_ids(
        Kokkos::view_alloc(space, Kokkos::WithoutInitializing, ids.label()),
        n_imports);
    distributor.doPostsAndWaits(space, ids, import_ids);
    ids = import_ids;
  }

  {
    Labels import_labels(
        Kokkos::view_alloc(space, Kokkos::WithoutInitializing, labels.label()),
        n_imports);
    distributor.doPostsAndWaits(space, labels, import_labels);
    labels = import_labels;
  }
}

struct MergePair
{
  long long from;
  long long to;

private:
  // performs lexicographical comparison by comparing first the weights and then
  // the unordered pair of vertices
  friend KOKKOS_FUNCTION constexpr bool operator<(MergePair const &lhs,
                                                  MergePair const &rhs)
  {
    if (lhs.from < rhs.from)
      return true;
    if (lhs.from == rhs.from)
      return lhs.to < rhs.to;
    return false;
  }
  friend KOKKOS_FUNCTION constexpr bool operator==(MergePair const &lhs,
                                                   MergePair const &rhs)
  {
    return lhs.from == rhs.from && lhs.to == rhs.to;
  }
  friend std::ostream &operator<<(std::ostream &os, MergePair const &mp)
  {
    return os << "{" << mp.from << " -> " << mp.to << "}";
  }
};

template <typename ExecutionSpace, typename CorePoints, typename Labels,
          typename GhostOffsets, typename GhostIds, typename GhostLabels,
          typename MergePairs>
void computeMergePairs(ExecutionSpace const &space, CorePoints const &is_core,
                       Labels &local_labels, GhostOffsets const &ghost_offsets,
                       GhostIds const &ghost_ids,
                       GhostLabels const &ghost_labels, MergePairs &merge_pairs)
{
  std::string prefix = "ArborX::DistributedDBSCAN::computeMergePairs";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  KOKKOS_ASSERT(ghost_ids.size() == ghost_labels.size());

  Kokkos::resize(Kokkos::view_alloc(space, Kokkos::WithoutInitializing),
                 merge_pairs, ghost_labels.size());

  if (ghost_labels.size() == 0)
    return;

  int num_merge_pairs;
  Kokkos::parallel_scan(
      prefix + "process_labels",
      Kokkos::RangePolicy(space, 0, ghost_offsets.size() - 1),
      KOKKOS_LAMBDA(int const i, int &update, bool is_final) {
        auto const begin = ghost_offsets(i);
        auto const end = ghost_offsets(i + 1);
        auto const id = ghost_ids(begin);
        auto local_label = local_labels(id);
        bool const is_local_valid = (local_label != -1);

        int num_valid = (end - begin) + (is_local_valid);
        if (num_valid < 2)
        {
          // A noise point or a point with a single label
          return;
        }

        if (!is_core(id))
        {
          // A border point with multiple labels
          if (is_final && !is_local_valid)
          {
            // Update local label if it is invalid (all imported labels are
            // valid as we filter out noise before communicating)
            local_labels(id) = ghost_labels(begin);
          }

          return;
        }

        // A core point with multiple labels
        auto min_label = (is_local_valid ? local_label : LLONG_MAX);
        for (auto j = begin; j < end; ++j)
        {
          auto const label_j = ghost_labels(j);
          KOKKOS_ASSERT(label_j != -1);
          min_label = Kokkos::min(label_j, min_label);
        }

        if (is_local_valid && local_label != min_label)
        {
          if (is_final)
          {
            merge_pairs(update) = {local_label, min_label};
            local_labels(id) = min_label;
          }
          ++update;
        }

        for (auto j = begin; j < end; ++j)
        {
          auto label_j = ghost_labels(j);
          if (label_j == min_label)
            continue;

          if (is_final)
            merge_pairs(update) = {label_j, min_label};
          ++update;
        }
      },
      num_merge_pairs);
  Kokkos::resize(space, merge_pairs, num_merge_pairs);
}

template <typename ExecutionSpace, typename MergePairs>
void sortAndFilterMergePairs(ExecutionSpace const &space,
                             MergePairs &merge_pairs)
{
  std::string prefix = "ArborX::DistributedDBSCAN::sortAndFilterMergePairs";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  auto const n = merge_pairs.size();
  if (n == 0)
    return;

  if ((long long)n > (long long)std::numeric_limits<int>::max() / 2)
    Kokkos::abort("Too many merge pairs to sort/filter");

  using MemorySpace = typename MergePairs::memory_space;
  using Labels = Kokkos::View<int *, MemorySpace>;
  using Indices = Kokkos::View<long long *, MemorySpace>;

  int const num_merge_pairs = merge_pairs.size();
  Indices vertices(Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                                      prefix + "vertices"),
                   2 * num_merge_pairs);
  Kokkos::parallel_for(
      prefix + "collect_vertices",
      Kokkos::RangePolicy(space, 0, num_merge_pairs), KOKKOS_LAMBDA(int i) {
        vertices(2 * i) = merge_pairs(i).from;
        vertices(2 * i + 1) = merge_pairs(i).to;
      });
  Kokkos::sort(space, vertices);

  auto unique_vertices =
      KokkosExt::cloneWithoutInitializingNorCopying(space, vertices);
  int num_unique_vertices;
  Kokkos::parallel_scan(
      prefix + "unique_vertices",
      Kokkos::RangePolicy(space, 0, vertices.size()),
      KOKKOS_LAMBDA(int i, int &update, bool is_final) {
        if (i > 0 && vertices(i) == vertices(i - 1))
          return;
        if (is_final)
          unique_vertices(update) = vertices(i);
        ++update;
      },
      num_unique_vertices);
  Kokkos::resize(space, unique_vertices, num_unique_vertices);

  Labels labels(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing, prefix + "labels"),
      num_unique_vertices);
  KokkosExt::iota(space, labels);
  UnionFind<Labels> union_find(labels);

  Kokkos::parallel_for(
      prefix + "union_merge_pairs",
      Kokkos::RangePolicy(space, 0, num_merge_pairs), KOKKOS_LAMBDA(int i) {
        auto lower_bound = [&v = unique_vertices](long long x) {
          return KokkosExt::lower_bound(v.data(), v.data() + v.size(), x) -
                 v.data();
        };
        union_find.merge(lower_bound(merge_pairs(i).from),
                         lower_bound(merge_pairs(i).to));
      });

  // Emit a star for each component. Since unique_vertices is sorted, the
  // representative has the smallest label and the resulting pairs are already
  // sorted by their unique "from" labels, as required by relabel().
  auto new_merge_pairs =
      KokkosExt::cloneWithoutInitializingNorCopying(space, merge_pairs);
  int num_new_merge_pairs;
  Kokkos::parallel_scan(
      prefix + "emit_component_stars",
      Kokkos::RangePolicy(space, 0, num_unique_vertices),
      KOKKOS_LAMBDA(int i, int &update, bool is_final) {
        int representative = union_find.representative(i);
        if (representative == i)
          return;
        if (is_final)
          new_merge_pairs(update) = {unique_vertices(i),
                                     unique_vertices(representative)};
        ++update;
      },
      num_new_merge_pairs);
  Kokkos::resize(space, new_merge_pairs, num_new_merge_pairs);
  merge_pairs = new_merge_pairs;
}

template <typename ExecutionSpace, typename Pairs>
void communicateMergePairs(MPI_Comm comm, ExecutionSpace const &space,
                           Pairs const &local_merge_pairs,
                           Pairs &global_merge_pairs)
{
  std::string prefix = "ArborX::DistributedDBSCAN::communicateMergePairs";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  std::vector<std::uint64_t> counts;
  std::vector<std::uint64_t> offsets;
  computeCountsAndOffsets(comm, local_merge_pairs.size(), counts, offsets);

  int comm_rank;
  MPI_Comm_rank(comm, &comm_rank);

  auto global_n = offsets.back();
  auto slice = Kokkos::make_pair(offsets[comm_rank], offsets[comm_rank + 1]);

  // MPI_Allgatherv uses int counts and displacements. Keep the point counts
  // and offsets wide until converting the byte layout for this call.
  auto const sc = sizeof(typename Pairs::value_type);
  std::vector<int> byte_counts(counts.size());
  std::vector<int> byte_offsets(offsets.size());
  std::transform(counts.begin(), counts.end(), byte_counts.begin(),
                 [sc](auto x) { return static_cast<int>(x * sc); });
  std::transform(offsets.begin(), offsets.end(), byte_offsets.begin(),
                 [sc](auto x) { return static_cast<int>(x * sc); });

  Kokkos::resize(Kokkos::view_alloc(space, Kokkos::WithoutInitializing),
                 global_merge_pairs, global_n);

#ifdef ARBORX_ENABLE_GPU_AWARE_MPI
  Kokkos::deep_copy(space, Kokkos::subview(global_merge_pairs, slice),
                    local_merge_pairs);
  space.fence(prefix + " (fill on device done before MPI_Allgatherv)");

  MPI_Allgatherv(MPI_IN_PLACE, 0, MPI_DATATYPE_NULL,
                 static_cast<void *>(global_merge_pairs.data()),
                 byte_counts.data(), byte_offsets.data(), MPI_BYTE, comm);
#else
  Kokkos::DefaultHostExecutionSpace host_exec;
  auto global_merge_pairs_host = Kokkos::create_mirror_view(
      Kokkos::view_alloc(host_exec, Kokkos::WithoutInitializing),
      global_merge_pairs);
  host_exec.fence();
  Kokkos::deep_copy(space, Kokkos::subview(global_merge_pairs_host, slice),
                    local_merge_pairs);
  space.fence();

  MPI_Allgatherv(MPI_IN_PLACE, 0, MPI_DATATYPE_NULL,
                 static_cast<void *>(global_merge_pairs_host.data()),
                 byte_counts.data(), byte_offsets.data(), MPI_BYTE, comm);

  Kokkos::deep_copy(space, global_merge_pairs, global_merge_pairs_host);
  space.fence(prefix + " (host staging buffer must outlive the copy)");
#endif
}

template <typename ExecutionSpace, typename MergePairs, typename Labels>
void relabel(ExecutionSpace const &space, MergePairs const &merge_pairs,
             Labels &labels)
{
  std::string prefix = "ArborX::DistributedDBSCAN::relabel";
  Kokkos::Profiling::ScopedRegion guard(prefix);
  prefix += "::";

  using MemorySpace = typename Labels::memory_space;

  int const num_merge_pairs = merge_pairs.size();

  // unzip
  Kokkos::View<long long *, MemorySpace> from(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing, prefix + "from"),
      num_merge_pairs);
  Kokkos::View<long long *, MemorySpace> to(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing, prefix + "to"),
      num_merge_pairs);
  Kokkos::parallel_for(
      prefix + "unzip", Kokkos::RangePolicy(space, 0, num_merge_pairs),
      KOKKOS_LAMBDA(int i) {
        from(i) = merge_pairs(i).from;
        to(i) = merge_pairs(i).to;
      });

  Kokkos::parallel_for(
      prefix + "relabel", Kokkos::RangePolicy(space, 0, labels.size()),
      KOKKOS_LAMBDA(int i) {
        auto label = labels(i);
        int pos = num_merge_pairs;
        while (true)
        {
          int next = KokkosExt::lower_bound(
                         from.data(), from.data() + num_merge_pairs, label) -
                     from.data();
          if (next == num_merge_pairs || from(next) != label)
            break;

          pos = next;
          label = to(pos);
        }
        if (pos != num_merge_pairs)
          labels(i) = label;
      });
}

} // namespace ArborX::Details

#endif
