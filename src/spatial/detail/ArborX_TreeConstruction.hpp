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

#ifndef ARBORX_TREE_CONSTRUCTION_HPP
#define ARBORX_TREE_CONSTRUCTION_HPP

inline double insert_leaf;
inline double insert_node;
#include <algorithms/ArborX_Expand.hpp>
#include <algorithms/ArborX_Reducer.hpp>
#include <detail/ArborX_Node.hpp> // #define
#include <detail/ArborX_Node.hpp> // makeLeafNode
#include <kokkos_ext/ArborX_KokkosExtArithmeticTraits.hpp>
#include <misc/ArborX_Exception.hpp>

#include <Kokkos_BitManipulation.hpp>
#include <Kokkos_Core.hpp>

#include <bitset>
#include <cstdio>

namespace ArborX::Details::TreeConstruction
{

template <typename ExecutionSpace, typename Indexables, typename Box>
inline void calculateBoundingBoxOfTheScene(ExecutionSpace const &space,
                                           Indexables const &indexables,
                                           Box &scene_bounding_box)
{
  Kokkos::parallel_reduce(
      "ArborX::TreeConstruction::calculate_bounding_box_of_the_scene",
      Kokkos::RangePolicy(space, 0, indexables.size()),
      KOKKOS_LAMBDA(int i, Box &update) {
        using Details::expand;
        expand(update, indexables(i));
      },
      GeometryReducer<Box>(scene_bounding_box));
}

template <typename ExecutionSpace, typename Values, typename IndexableGetter,
          typename Nodes, typename BoundingVolume>
inline void
initializeSingleLeafTree(ExecutionSpace const &space, Values const &values,
                         IndexableGetter const &indexable_getter,
                         Nodes const &leaf_nodes, BoundingVolume &bounds)
{
  ARBORX_ASSERT(leaf_nodes.extent(0) == 1);
  ARBORX_ASSERT(values.size() == 1);

  // Skip initialization so that we don't execute a kernel launch
  Kokkos::View<BoundingVolume, typename Nodes::memory_space> bounding_volume(
      Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                         "ArborX::BVH::getSingleLeafBounds::bounding_volume"));
  Kokkos::parallel_for(
      "ArborX::TreeConstruction::initialize_single_leaf_tree",
      Kokkos::RangePolicy(space, 0, 1), KOKKOS_LAMBDA(int) {
        leaf_nodes(0) = makeLeafNode(values(0));
        BoundingVolume bv;
        expand(bv, indexable_getter(leaf_nodes(0).value));
        bounding_volume() = bv;
      });

  Kokkos::deep_copy(
      space,
      Kokkos::View<BoundingVolume, Kokkos::HostSpace, Kokkos::MemoryUnmanaged>(
          &bounds),
      bounding_volume);
}

template <typename Values, typename IndexableGetter,
          typename PermutationIndices, typename LinearOrdering,
          typename LeafNodes, typename InternalNodes, typename PrefixNodes,
          typename LeafPrimitives, typename RootID>
class GenerateHierarchy
{
  static constexpr int UNTOUCHED_NODE = -1;

  using MemorySpace = typename LeafNodes::memory_space;
  using LinearOrderingValueType = typename LinearOrdering::non_const_value_type;
  using BoundingVolume =
      typename InternalNodes::value_type::bounding_volume_type;

public:
  struct Stackless
  {};

  // HERE!!!!!!!!!!!!!!!!!!!!!!!!!!!!!1
  template <typename ExecutionSpace>
  GenerateHierarchy(ExecutionSpace const &space, Values const &values,
                    IndexableGetter const &indexable_getter,
                    PermutationIndices const &permutation_indices,
                    LinearOrdering const &sorted_morton_codes,
                    LeafNodes leaf_nodes, InternalNodes internal_nodes,

                    PrefixNodes prefix_nodes, LeafPrimitives leaf_primitives,
                    RootID root_id, BoundingVolume &bounds)
      : _values(values)
      , _indexable_getter(indexable_getter)
      , _permutation_indices(permutation_indices)
      , _sorted_morton_codes(sorted_morton_codes)
      , _leaf_nodes(leaf_nodes)
      , _internal_nodes(internal_nodes)

      , _prefix_nodes(prefix_nodes)
      , _leaf_primitives(leaf_primitives)

      , _root_id(root_id)

      , _ranges(Kokkos::view_alloc(space, Kokkos::WithoutInitializing,
                                   "ArborX::BVH::BVH::ranges"),
                internal_nodes.extent(0))
      , _num_internal_nodes(_internal_nodes.extent_int(0))
  {
#ifdef STACKLESS_ALGORITHM

    // Set root_id
    // Copy device -> host

    auto first_subview =
        Kokkos::subview(_sorted_morton_codes, std::pair<int, int>{0, 1});
    auto first =
        Kokkos::create_mirror_view_and_copy(Kokkos::HostSpace{}, first_subview);

    auto last_subview = Kokkos::subview(
        _sorted_morton_codes,
        std::pair<int, int>{_values.size() - 1, _values.size()});
    auto last =
        Kokkos::create_mirror_view_and_copy(Kokkos::HostSpace{}, last_subview);

    auto id = getCommonPrefixFromLeaves(first(0), last(0));
    Kokkos::deep_copy(_root_id, id);
#endif

    Kokkos::deep_copy(space, _ranges, UNTOUCHED_NODE);

#ifdef STACKLESS_ALGORITHM
    Kokkos::parallel_for("ArborX::TreeConstruction::generate_hierarchy",
                         Kokkos::RangePolicy<ExecutionSpace, Stackless>(
                             space, 0, leaf_nodes.extent(0)),
                         *this);

#else
    Kokkos::parallel_for("ArborX::TreeConstruction::generate_hierarchy",
                         Kokkos::RangePolicy(space, 0, leaf_nodes.extent(0)),
                         *this);

#endif
   // printf("unordered map operations insert leaf: %f  insert node: %f ****\n", insert_leaf,insert_node);

    // int ext = leaf_nodes.extent(0);
    // for (int i = 0; i < ext; i++)
    // this->operator()(i);
    // this->operator()(Stackless{}, i);

    Kokkos::deep_copy(
        space,
        Kokkos::View<BoundingVolume, Kokkos::HostSpace,
                     Kokkos::MemoryUnmanaged>(&bounds),
        Kokkos::View<BoundingVolume const, MemorySpace,
                     Kokkos::MemoryUnmanaged>(getRootBoundingVolumePtr()));
  }

  KOKKOS_FUNCTION
  BoundingVolume const *getRootBoundingVolumePtr() const
  {
    // Need address of the root node's bounding box to copy it back on the host,
    // but can't access node elements from the constructor since the data is on
    // the device.
    return &_internal_nodes.data()->bounding_volume;
  }

  using DeltaValueType = std::make_signed_t<LinearOrderingValueType>;

  KOKKOS_FUNCTION
  auto internalIndex(int const i) const { return i + _num_internal_nodes + 1; }

  KOKKOS_FUNCTION
  DeltaValueType delta(int const i) const
  {
    // Per Apetrei:
    //   Because we already know where the highest differing bit is for each
    //   internal node, the delta function basically represents a distance
    //   metric between two keys. Unlike the delta used by Karras, we are
    //   interested in the index of the highest differing bit and not the length
    //   of the common prefix. In practice, logical xor can be used instead of
    //   finding the index of the highest differing bit as we can compare the
    //   numbers. The higher the index of the differing bit, the larger the
    //   number.

    constexpr auto max_value =
        KokkosExt::ArithmeticTraits::finite_max<DeltaValueType>::value;
    constexpr auto min_value =
        KokkosExt::ArithmeticTraits::finite_min<DeltaValueType>::value;

    // This check is here simply to avoid code complications in the main
    // operator
    if (i < 0 || i >= _num_internal_nodes)
      return max_value;

    // The Apetrei's paper does not mention dealing with duplicate indices. We
    // follow the original Karras idea in this situation:
    //   The case of duplicate Morton codes has to be handled explicitly, since
    //   our construction algorithm relies on the keys being unique. We
    //   accomplish this by augmenting each key with a bit representation of
    //   its index, i.e. k_i = k_i <+> i, where <+> indicates string
    //   concatenation.
    // In this case, if the Morton indices are the same, we want to compare is.
    // We also want the result in this situation to always be less than any
    // Morton comparison. Thus, we add LLONG_MIN to it.
    auto const x = _sorted_morton_codes(i) ^ _sorted_morton_codes(i + 1);

#ifdef TRACE_PRINTING
    // auto print_bin = [&](int num) {
    //   for (int i = _morton_code_bit_len; i >= 0; --i)
    //     printf("%d", (num >> i) & 1);
    // };
    // printf("delta of (%d=%d,%d=%d): \n", i, _sorted_morton_codes(i), i + 1,
    //        _sorted_morton_codes(i + 1));
    // print_bin(_sorted_morton_codes(i));
    // printf("\n");
    // print_bin(_sorted_morton_codes(i + 1));
    // printf("\n");
#endif

    auto ret = x + (!x) * (min_value + (i ^ (i + 1))) - 1;

    return ret;
    // return x + (!x) * (min_value + (i ^ (i + 1))) - 1;
    //                                             ^^^
    //  When using 63 bits for Morton codes, the LLONG_MAX is actually a valid
    //  code. As we want the return statement above to return a value always
    //  greater than anything here, we downshift by 1.
  }

  KOKKOS_FUNCTION
  DeltaValueType longest_common_prefix(int const i, int const j) const
  {

    constexpr auto max_value =
        KokkosExt::ArithmeticTraits::finite_max<DeltaValueType>::value;
    constexpr auto min_value =
        KokkosExt::ArithmeticTraits::finite_min<DeltaValueType>::value;

    // This check is here simply to avoid code complications in the main
    // operator

    //?? shouldnt i<_sorted_morton_codes.length
    if (i < 0 || i >= _num_internal_nodes)
      return max_value;

    auto const x = _sorted_morton_codes(i) ^ _sorted_morton_codes(j);

    return x + (!x) * (min_value + (i ^ (i + 1))) - 1;
  }

  template <typename Node>
  KOKKOS_FUNCTION void setRope(Node &node, int range_right,
                               DeltaValueType delta_right) const
  {
    int rope;
    if (range_right != _num_internal_nodes)
    {
      // The way Karras indices constructed, the rope is going to be the right
      // child of the first internal node that we are in the left subtree of.
      // The determination of whether that node is internal or leaf requires an
      // additional delta() evaluation.
      rope = (delta_right < delta(range_right + 1)
                  ? range_right + 1
                  : internalIndex(range_right + 1));
    }
    else
    {
      // The node is on the right-most path in the tree. The only reason we
      // need to set it is that nodes may have been allocated without
      // initializing.
      rope = ROPE_SENTINEL;
    }
    node.rope = rope;
  }

  // Added

#ifdef STACKLESS_ALGORITHM
 KOKKOS_FUNCTION  void operator()(Stackless, int i) const
  {

#ifdef TRACE_PRINTING
    auto print_bin = [&](unsigned long long num) {
      for (int i = _morton_code_bit_len; i >= 0; --i)
        printf("%lld", (num >> i) & 1ULL);
      printf("\n");
    };
#endif

    // algorithm1
   
    // Index in the original order values were given in
    auto const original_index = _permutation_indices(i);
    auto primitive = _values(original_index);

    // Initialize leaf primitive
    unsigned long long node_id = setMortonCodeLengthBit(_sorted_morton_codes(i));
    
    {
      //Kokkos::Timer timer;

      auto result = _leaf_primitives.insert(node_id, primitive);
      if (result.failed())
      {
        printf(" Leaf FAILED!\n");
        // int index = Kokkos::atomic_fetch_add(&count(), 1);
        // overflow(index) = Entry{node_id, primitive};
      }
      //insert_leaf += timer.seconds();
    }




    BoundingVolume bounding_volume{};
    expand(bounding_volume, _indexable_getter(primitive));

    // For a leaf node, the range is just one index
    int range_left = i;
    int range_right = i;

    auto delta_left = delta(range_left - 1);
    auto delta_right = delta(range_right);

    // Walk toward the root
#ifdef TRACE_PRINTING
    printf("leaf: %d\n Start Loop\n", i);
#endif

    /*
      Kokkos::Timer timer;
      double time = timer.seconds();
    */
    do
    {
      int code_length = getCodeLength(node_id);
#ifdef TRACE_PRINTING
      printf("node_id: ");
      print_bin(node_id);
      printf("\n\n");
#endif

      // 1.Determine parent_split_position based on determining if this node is
      // left or right child of its parent
      bool const is_left_child = (delta_right < delta_left);
      int const parent_split_position =
          is_left_child ? range_right : range_left - 1;

      // 1. Update ranges: ranges will be equal parent ranges.

      if (is_left_child)
      {
        range_right = Kokkos::atomic_compare_exchange(
            &_ranges(parent_split_position), UNTOUCHED_NODE, range_left);
        if (range_right == UNTOUCHED_NODE)
          break;

        delta_right = delta(range_right);
      }
      else
      {
        range_left = Kokkos::atomic_compare_exchange(
            &_ranges(parent_split_position), UNTOUCHED_NODE, range_right);
        if (range_left == UNTOUCHED_NODE)
          break;

        delta_left = delta(range_left - 1);
      }

      Kokkos::load_fence();

      // Get children indexes of that parent
      // (which are the current node and its sibling)
      unsigned long long left_child_id =
          (parent_split_position == range_left)
              ? setMortonCodeLengthBit(_sorted_morton_codes(range_left))
              : getCommonPrefixFromLeaves(
                    _sorted_morton_codes(range_left),
                    _sorted_morton_codes(parent_split_position));

      unsigned long long right_child_id =
          (parent_split_position + 1 == range_right)
              ? setMortonCodeLengthBit(_sorted_morton_codes(range_right))
              : getCommonPrefixFromLeaves(
                    _sorted_morton_codes(range_right),
                    _sorted_morton_codes(parent_split_position + 1));

      unsigned long long sibling_id =
          is_left_child ? right_child_id : left_child_id;
      bool is_sibling_node_leaf =
          (is_left_child) ? (parent_split_position + 1 == range_right)
                          : (parent_split_position == range_left);

      // update bounding box for the parent: expand the current node bounding
      // box with its sibling node's.
      if (is_sibling_node_leaf)
      {
        auto idx = _leaf_primitives.find(sibling_id);

       
        // comment assert
        //assert(_leaf_primitives.valid_at(idx));
        expand(bounding_volume, _indexable_getter(_leaf_primitives.value_at(idx)));
      }
      else
      {

        auto idx = _prefix_nodes.find(sibling_id);
        // comment assert
        //assert(_prefix_nodes.valid_at(idx));
        expand(bounding_volume, _prefix_nodes.value_at(idx).bounding_volume);
      }

      // Having the full range for the parent, we can compute its index
      unsigned long long parent_id = getCommonPrefixFromLeaves(
          _sorted_morton_codes(range_left), _sorted_morton_codes(range_right));

      auto parent_node = PrefixNode<BoundingVolume>{};
      parent_node.left_child = left_child_id;
      parent_node.right_child = right_child_id;
      parent_node.bounding_volume = bounding_volume;

      {
           // Kokkos::Timer timer;
            auto result = _prefix_nodes.insert(parent_id, parent_node);
            //insert_node += timer.seconds();

            if (result.failed())
            {
              printf("Parent FAILED!\n");
              // int index = Kokkos::atomic_fetch_add(&count(), 1);
              // overflow(index) = Entry{node_id, primitive};
            }
      }


#ifdef TRACE_PRINTING
      //// print bounding box:
      // printf("parent_node BV: \n");
      // for (int k = 0; k < 3; k++)
      //   printf("%f ", bounding_volume._min_corner[k]);
      // printf("\n");
      // for (int k = 0; k < 3; k++)
      //   printf("%f ", bounding_volume._max_corner[k]);
      // printf("\n");
      // printf("---------------------\n");

      /*printf("code_length: %d\n", code_length);
      printf("parent: ");
      print_bin(node);

      printf("ranges: (%d,%d) \n", range_left, range_right);

      printf("left:  ");
      print_bin(left_child_id);
      printf("right: ");
      print_bin(right_child_id);

      printf("------------------------\n");*/
#endif

      node_id = parent_id;

    } while (node_id != _root_id());
    
#ifdef TRACE_PRINTING
    printf("Loop Done\n===========================================\n");
#endif
  }
#endif

  KOKKOS_FUNCTION void operator()(int i) const
  {
    // algorithm2
  
    // Index in the original order values were given in
    auto const original_index = _permutation_indices(i);

    // Initialize leaf node
    auto &leaf_node = _leaf_nodes(i);
    leaf_node = makeLeafNode(_values(original_index));

    BoundingVolume bounding_volume{};
    expand(bounding_volume, _indexable_getter(leaf_node.value));

    // For a leaf node, the range is just one index
    int range_left = i;
    int range_right = i;

    auto delta_left = delta(range_left - 1);
    auto delta_right = delta(range_right);

    setRope(leaf_node, range_right, delta_right);

    // Walk toward the root and do process it even though technically its
    // bounding box has already been computed (bounding box of the scene)
    auto const root = internalIndex(0);

#ifdef TRACE_PRINTING
    printf("leaf: %d\n Start Loop\n-------\n", i);
#endif

   
    do
    {

#ifdef TRACE_PRINTING
      printf("i: %d\n", i);
#endif

      // Determine whether this node is left or right child of its parent
      bool const is_left_child = (delta_right < delta_left);

#ifdef TRACE_PRINTING
      if (is_left_child)
        printf("left child\n");
      else
        printf("right child\n");
#endif

      int left_child;
      if (is_left_child)
      {
        // The main benefit of the Apetrei index (which is also called a split
        // in the Karras algorithm) is that each child can compute it based
        // just on the child's range. This is different from a Karras index,
        // where the index can only be computed based on the range of the
        // parent, and thus requires knowing the ranges of both children.
        int const apetrei_parent = range_right;

        // The range of the parent is the union of the ranges of children. Each
        // child updates one of these range values, the farthest from the
        // split. The first thread up stores the updated range value (which
        // also serves as a flag). The second thread up finishes constructing
        // the full parent range.
        range_right = Kokkos::atomic_compare_exchange(
            &_ranges(apetrei_parent), UNTOUCHED_NODE, range_left);

        // Use an atomic flag per internal node to terminate the first
        // thread that enters it, while letting the second one through.
        // This ensures that every node gets processed only once, and not
        // before both of its children are processed.
        if (range_right == UNTOUCHED_NODE)
          break;

        // This is slightly convoluted due to the fact that the indices of leaf
        // nodes have to be shifted. The determination whether the other child
        // is a leaf node depends on the position of the split (which is
        // apetrei index) to the range boundary.
        left_child = i;
        int right_child = apetrei_parent + 1;

#ifdef TRACE_PRINTING
        printf("left_child: %d\n", left_child);
        printf("right_child: %d \n", right_child);
#endif

        bool const right_child_is_leaf = (right_child == range_right);

        delta_right = delta(range_right);

        // Memory synchronization below ensures write from other threads to the
        // child bounding volume memory location are visible from the current
        // thread.
        // NOTE we need acquire semantics at the device scope
        Kokkos::load_fence();
        if (right_child_is_leaf)
          expand(bounding_volume,
                 _indexable_getter(_leaf_nodes(right_child).value));
        else
          expand(bounding_volume, _internal_nodes(right_child).bounding_volume);
      }
      else
      {
        // The comments for this clause are identical to the ones above (in the
        // if clause), and thus omitted for brevity.

        int const apetrei_parent = range_left - 1;

        range_left = Kokkos::atomic_compare_exchange(
            &_ranges(apetrei_parent), UNTOUCHED_NODE, range_right);
        if (range_left == UNTOUCHED_NODE)
          break;

        left_child = apetrei_parent;

#ifdef TRACE_PRINTING
        printf("left_child: %d\n", left_child);
#endif

        bool const left_child_is_leaf = (left_child == range_left);

        delta_left = delta(range_left - 1);

        Kokkos::load_fence();
        if (left_child_is_leaf)
          expand(bounding_volume,
                 _indexable_getter(_leaf_nodes(left_child).value));
        else
          expand(bounding_volume, _internal_nodes(left_child).bounding_volume);

        if (!left_child_is_leaf)
          left_child = internalIndex(left_child);
      }

      // Having the full range for the parent, we can compute the Karras index.
      int const karras_parent =
          delta_right < delta_left ? range_right : range_left;

#ifdef TRACE_PRINTING
      printf("\n");
      printf("range_left: %d\n", range_left);
      printf("range_right: %d\n", range_right);

      printf("delta_left: %d\n", delta_left);
      printf("delta_right: %d\n", delta_right);

      printf("karras_parent: %d\n", karras_parent);
#endif

      auto &parent_node = _internal_nodes(karras_parent);

      parent_node.left_child = left_child;
      setRope(parent_node, range_right, delta_right);
      parent_node.bounding_volume = bounding_volume;

#ifdef TRACE_PRINTING
      printf("parent_node BV: \n");
      for (int k = 0; k < 3; k++)
        printf("%f ", bounding_volume._min_corner[k]);
      printf("\n");
      for (int k = 0; k < 3; k++)
        printf("%f ", bounding_volume._max_corner[k]);
      printf("\n");
      printf("---------------------\n");
#endif

      i = internalIndex(karras_parent);
    } while (i != root);

#ifdef TRACE_PRINTING
    printf("Loop Done\n===========================================\n");
#endif
  }

private:
  Values _values;
  IndexableGetter _indexable_getter;
  PermutationIndices _permutation_indices;
  LinearOrdering _sorted_morton_codes;
  LeafNodes _leaf_nodes;
  InternalNodes _internal_nodes;

  PrefixNodes _prefix_nodes;
  LeafPrimitives _leaf_primitives;
  RootID _root_id;

  Kokkos::View<int *, MemorySpace> _ranges;
  int _num_internal_nodes;

  // Stackless
#ifdef STACKLESS_ALGORITHM
#if MORTON_LENGTH == 63
  int const _morton_code_bit_len = 63;
#elif MORTON_LENGTH == 10 // for tracing
  int const _morton_code_bit_len = 10;
#endif
#endif

#ifdef STACKLESS_ALGORITHM

  KOKKOS_FUNCTION auto getCodeLength(unsigned long long prefix) const
  {

#ifdef STACKLESS_ALGORITHM
#if MORTON_LENGTH == 63
    // normal logic for any datatype
    return _morton_code_bit_len - Kokkos::countl_zero(prefix);
#elif MORTON_LENGTH == 10
    // the data type is still 64
    return 63 - Kokkos::countl_zero(prefix);
#endif
#endif

    // i.e: x=8 (1000)  ---->     63-60 = 3
    // return bvh._morton_code_bit_len - __clzll(_root_id);
  }

  KOKKOS_FUNCTION unsigned long long
  getCommonPrefix(unsigned long long code1, unsigned long long code2) const
  {
    /*
    * Example:

      00..00110101
      00..00001110

     (the most significant 1 bit indicates length)
     actual codes:

     00..00010101
     00..00000110

      They have longest common prefix: "1" (length=1)
      the longest prefix is returned with 1 bit at 1th position to indicate
    length returned code:  "00..00000011"
    */

    // 1.Align both codes (make the length bits in same position)
    /*
    * 00110101  len=5 ----> 00001101  (longer code shifted right)
      00001110  len=3 ----> 00001110  (unchanged)
    */
    int code1_length = getCodeLength(code1);
    int code2_length = getCodeLength(code2);

    if (code1_length >= code2_length)
      code1 >>= (code1_length - code2_length);
    else
      code2 >>= (code2_length - code1_length);

    // comment assert
    //assert(code1 & (1ULL << min(code1_length, code2_length)));
    //assert(code2 & (1ULL << min(code1_length, code2_length)));

    // 2.Compute length of longest common prefix

    // Equal parts when Xored give 0's (The length bit will be zero)
    /*
         Xored:
         000001101  ---> # leading zeros=5
         000001110  --->
             |
             v
         000000011  ---> # leading zeros=7

    Actual equal bits = 7-5-1 = 1 bit

   Explanation:
   -----------
       [00000]'1'101
       [00000]'1'110
              |
              v
       [00000]'0'011
                 |
                 The only zero that indicates an equal part
   */
    // The new leading zeros that didn't exist before will indicate the equal
    // part The longest common prefix = new leading zeros - initial leading
    // zeros - length bit
    int common_prefix_length =
        Kokkos::countl_zero(code1 ^ code2) - Kokkos::countl_zero(code1) - 1;

    // 3. Get longest common prefix
    /*

    */
    // We will take any of the 2 codes
    // Remove length bit
    // Shift it right to have the needed length
    // (Get rid of unequal part which is = length of code - common prefixlength
    // Set the length bit of the obtained code
    unsigned long long longest_common_prefix = code1;
    longest_common_prefix &= (~(1ULL << min(code1_length, code2_length)));
    longest_common_prefix >>=
        (min(code1_length, code2_length) - common_prefix_length);
    longest_common_prefix |= (1ULL << common_prefix_length);

    return longest_common_prefix;
  }

  KOKKOS_FUNCTION unsigned long long
  getCommonPrefixFromLeaves(unsigned long long code1,
                            unsigned long long code2) const
  {
    // code1 and code2 are morton codes at leaves.
    // We should set their bits at position: _morton_code_bit_len-1
    code1 |= (1ULL << _morton_code_bit_len);
    code2 |= (1ULL << _morton_code_bit_len);
    return getCommonPrefix(code1, code2);
  }

  KOKKOS_FUNCTION unsigned long long
  setMortonCodeLengthBit(unsigned long long code) const
  {
    return code | (1ULL << _morton_code_bit_len);
  }

#endif
};

template <typename ExecutionSpace, typename Values, typename IndexableGetter,
          typename... PermutationIndicesViewProperties,
          typename LinearOrderingValueType,
          typename... LinearOrderingViewProperties, typename LeafNodes,
          typename InternalNodes, typename PrefixNodes, typename LeafPrimitives,
          typename RootID>
void generateHierarchy(
    ExecutionSpace const &space, Values const &values,
    IndexableGetter const &indexable_getter,
    Kokkos::View<unsigned int *, PermutationIndicesViewProperties...>
        permutation_indices,
    Kokkos::View<LinearOrderingValueType *, LinearOrderingViewProperties...>
        sorted_morton_codes,
    LeafNodes leaf_nodes, InternalNodes internal_nodes,
    PrefixNodes prefix_nodes, LeafPrimitives leaf_primitives, RootID _root_id,
    typename InternalNodes::value_type::bounding_volume_type &bounds)
{
  using ConstPermutationIndices =
      Kokkos::View<unsigned int const *, PermutationIndicesViewProperties...>;
  using ConstLinearOrdering = Kokkos::View<LinearOrderingValueType const *,
                                           LinearOrderingViewProperties...>;

  GenerateHierarchy(space, values, indexable_getter,
                    ConstPermutationIndices(permutation_indices),
                    ConstLinearOrdering(sorted_morton_codes), leaf_nodes,
                    internal_nodes, prefix_nodes, leaf_primitives, _root_id,
                    bounds);
}

} // namespace ArborX::Details::TreeConstruction

#endif
