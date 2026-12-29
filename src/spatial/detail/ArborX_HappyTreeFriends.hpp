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

#ifndef ARBORX_HAPPY_TREE_FRIENDS_HPP
#define ARBORX_HAPPY_TREE_FRIENDS_HPP

#include <detail/ArborX_Node.hpp> // #define

#include <Kokkos_Assert.hpp> // KOKKOS_ASSERT
#include <Kokkos_BitManipulation.hpp>
#include <Kokkos_Macros.hpp>

#include <type_traits>

namespace ArborX::Details
{

struct HappyTreeFriends
{
  template <class BVH>
  static KOKKOS_FUNCTION int getRoot(BVH const &bvh)
  {
    KOKKOS_ASSERT(bvh.size() > 1);
    return bvh.size();
  }

  template <class BVH>
  static KOKKOS_FUNCTION bool isLeaf(BVH const &bvh, int i)
  {
    KOKKOS_ASSERT(bvh.size() > 1);
    KOKKOS_ASSERT(i >= 0 && i < 2 * (int)bvh.size() - 1);
    return i < (int)bvh.size();
  }

  template <class BVH>
  static KOKKOS_FUNCTION int internalIndex(BVH const &bvh, int i)
  {
    return i - (int)bvh.size();
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto const &getInternalBoundingVolume(BVH const &bvh,
                                                               int i)
  {
    return bvh._internal_nodes(internalIndex(bvh, i)).bounding_volume;
  }

  template <class BVH>
  static KOKKOS_FUNCTION decltype(auto) getIndexable(BVH const &bvh,
#ifdef STACKLESS_ALGORITHM
                                                     unsigned long long i
#else
                                                     int i
#endif
  )
  {
    return bvh._indexable_getter(getValue(bvh, i));
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto const &getValue(BVH const &bvh,
#ifdef STACKLESS_ALGORITHM
                                              unsigned long long i
#else
                                              int i
#endif
  )
  {

#ifdef STACKLESS_ALGORITHM
    // printf("%llu ******\n", i);
    auto idx = bvh._leaf_primitives.find(i);
    assert(bvh._leaf_primitives.valid_at(idx));
    return bvh._leaf_primitives.value_at(idx);
#else
    KOKKOS_ASSERT(i >= 0 && i < (int)bvh.size());
    return bvh._leaf_nodes(i).value;
#endif
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto getLeftChild(BVH const &bvh, int i)
  {
    KOKKOS_ASSERT(!isLeaf(bvh, i));
    return bvh._internal_nodes(internalIndex(bvh, i)).left_child;
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto getRightChild(BVH const &bvh, int i)
  {
    KOKKOS_ASSERT(!isLeaf(bvh, i));
    return getRope(bvh, getLeftChild(bvh, i));
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto getRope(BVH const &bvh, int i)
  {
    return (isLeaf(bvh, i) ? bvh._leaf_nodes(i).rope
                           : bvh._internal_nodes(internalIndex(bvh, i)).rope);
  }

  // Stackless

#ifdef STACKLESS_ALGORITHM

  template <class BVH>
  static KOKKOS_FUNCTION auto getCodeLength(BVH const &bvh,
                                            unsigned long long prefix)
  {
    /*
    ignore msb
    i.e:  1000     length = msb position = 3
    00000000010    length = 1
    */

#if MORTON_LENGTH == 63
    return bvh._morton_code_bit_len - Kokkos::countl_zero(prefix);
#elif MORTON_LENGTH == 10
    return 63 - Kokkos::countl_zero(prefix);
#endif

    // 0001000
    // i.e: x=8 (1000)  ---->     63-60 = 3
    // return bvh._morton_code_bit_len - __clzll(_root_id);
  }

  template <class BVH>
  static KOKKOS_FUNCTION unsigned long long
  getCommonPrefix(BVH const &bvh, unsigned long long code1,
                  unsigned long long code2)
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
    int code1_length = getCodeLength(bvh, code1);
    int code2_length = getCodeLength(bvh, code2);

    if (code1_length >= code2_length)
      code1 >>= (code1_length - code2_length);
    else
      code2 >>= (code2_length - code1_length);

    assert(code1 & (1ULL << min(code1_length, code2_length)));
    assert(code2 & (1ULL << min(code1_length, code2_length)));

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

  template <class BVH>
  static KOKKOS_FUNCTION bool isLeafPrimitive(BVH const &bvh,
                                              unsigned long long node_id)
  {
    KOKKOS_ASSERT(bvh.size() > 1);
    return getCodeLength(bvh, node_id) == bvh._morton_code_bit_len;
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto getLeafPrimitive(BVH const &bvh,
                                               unsigned long long node_id)
  {
    KOKKOS_ASSERT(isLeafPrimitive(bvh, node_id));
    auto idx = bvh._leaf_primitives.find(node_id);
    assert(bvh._leaf_primitives.valid_at(idx));
    return bvh._leaf_primitives.value_at(idx);
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto getPrefixNode(BVH const &bvh,
                                            unsigned long long node_id)
  {
    KOKKOS_ASSERT(!isLeafPrimitive(bvh, node_id));

    auto idx = bvh._prefix_nodes.find(node_id);
    assert(bvh._prefix_nodes.valid_at(idx));
    return bvh._prefix_nodes.value_at(idx);
  }

  // template <class BVH>
  // static KOKKOS_FUNCTION auto getLeftChild(BVH const &bvh, unsigned long long
  // node_id)
  //{
  //   KOKKOS_ASSERT(!isLeaf(bvh, node_id));
  //   return getPrefixNode(node_id, bvh).left_child;
  // }

  // template <class BVH>
  // static KOKKOS_FUNCTION auto getRightChild(BVH const &bvh, unsigned long
  // long node_id)
  //{
  //   KOKKOS_ASSERT(!isLeaf(bvh, node_id));
  //   return getPrefixNode(node_id, bvh).right_child;
  // }

  template <class BVH>
  static KOKKOS_FUNCTION unsigned long long
  getCommonPrefixFromLeaves(BVH const &bvh, unsigned long long code1,
                            unsigned long long code2)
  {
    // code1 and code2 are morton codes at leaves.
    // We should set their bits at position: _morton_code_bit_len-1
    code1 |= (1ULL << bvh._morton_code_bit_len);
    code2 |= (1ULL << bvh._morton_code_bit_len);
    return getCommonPrefix(bvh, code1, code2);
  }
  template <class BVH>
  static KOKKOS_FUNCTION unsigned long long
  setMortonCodeLengthBit(BVH const &bvh, unsigned long long code)
  {
    return code | (1ULL << bvh._morton_code_bit_len);
  }

  // update bitstack with this node
  template <class BVH>
  static KOKKOS_FUNCTION void addNodeToBitstack(BVH const &bvh,
                                                unsigned long long node_id,
                                                unsigned long long &bitstack)
  {
    KOKKOS_ASSERT(!isLeafPrimitive(bvh, node_id));

    int node_prefix_length = getCodeLength(bvh, node_id);
    bitstack |= (1ULL << node_prefix_length);

    return;
  }

  // check if node_id exists in ancestor_id subtree (or == is ancestor_id)
  template <class BVH>
  static KOKKOS_FUNCTION auto
  isAncestor(BVH const &bvh, unsigned long long ancestor_id,
             unsigned long long node_id, unsigned long long bitstack)
  {
    KOKKOS_ASSERT(bitstack);
    int node_prefix_length = getCodeLength(bvh, node_id);
    int ancestor_prefix_length = getCodeLength(bvh, bitstack);
    return ancestor_id ==
           (node_id >> (node_prefix_length - ancestor_prefix_length));
  }

  template <class BVH>
  static KOKKOS_FUNCTION auto getAncestorID(BVH const &bvh,
                                            unsigned long long node_id,
                                            unsigned long long bitstack)
  {
    KOKKOS_ASSERT(bitstack);
    int node_prefix_length = getCodeLength(bvh, node_id);
    int ancestor_prefix_length = getCodeLength(bvh, bitstack);
    return node_id >> (node_prefix_length - ancestor_prefix_length);
  }

  // this function changes bitstack
  template <class BVH>
  static KOKKOS_FUNCTION bool
  checkIfBacktrackAndUpdateBitstack(BVH const &bvh, unsigned long long node_id,
                                    unsigned long long &bitstack)
  {
    int prefix_length = getCodeLength(bvh, node_id);

    // this node is set in bitstack, thus it is a second visit.
    if (bitstack & (1uLL << prefix_length))
    {
      // remove bit in bitstack (we are done with this ancestor)
      bitstack &= ~(1uLL << prefix_length);
      return true;
    }
    return false;
  }
#endif
};
} // namespace ArborX::Details

#endif
