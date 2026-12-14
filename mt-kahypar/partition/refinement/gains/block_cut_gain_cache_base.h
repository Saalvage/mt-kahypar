/*******************************************************************************
 * MIT License
 *
 * This file is part of Mt-KaHyPar.
 *
 * Copyright (C) 2026 Stefan Koch <stefan.koch@student.kit.edu>
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

#pragma once

#include "kahypar-resources/meta/policy_registry.h"

#include "mt-kahypar/datastructures/hypergraph_common.h"
#include "mt-kahypar/datastructures/synchronized_edge_update.h"
#include "mt-kahypar/datastructures/array.h"
#include "mt-kahypar/datastructures/sparse_map.h"
#include "mt-kahypar/parallel/atomic_wrapper.h"
#include "mt-kahypar/macros.h"
#include "mt-kahypar/utils/range.h"
#include "mt-kahypar/partition/context.h"
#include "mt-kahypar/utils/approx_equal.h"

namespace mt_kahypar {

class BlockCutGainCacheBase {

  static constexpr HyperedgeID HIGH_DEGREE_THRESHOLD = ID(100000);

  using AdjacentBlocksIterator = IntegerIterator<PartitionID>;

 public:

  static constexpr bool requires_notification_before_update = false;
  static constexpr bool initializes_gain_cache_entry_after_batch_uncontractions = false;
  static constexpr bool invalidates_entries = true;

  BlockCutGainCacheBase() :
    _is_initialized(false),
    _k(kInvalidPartition),
    _current_k(kInvalidPartition),
    _gain_cache() { }

  BlockCutGainCacheBase(const Context&) :
    _is_initialized(false),
    _k(kInvalidPartition),
    _current_k(kInvalidPartition),
    _gain_cache() { }

  BlockCutGainCacheBase(const BlockCutGainCacheBase&) = delete;
  BlockCutGainCacheBase & operator= (const BlockCutGainCacheBase &) = delete;

  BlockCutGainCacheBase(BlockCutGainCacheBase&& other) = default;
  BlockCutGainCacheBase & operator= (BlockCutGainCacheBase&& other) = default;

  // ####################### Initialization #######################

  bool isInitialized() const {
    return _is_initialized;
  }

  void reset(HypernodeID /*num_nodes*/, const bool /*run_parallel*/ = true) {
    _is_initialized = false;
  }

  size_t size() const {
    return _gain_cache.size();
  }

  // ! Initializes all gain cache entries
  template<typename PartitionedHypergraph>
  void initializeGainCache(const PartitionedHypergraph& partitioned_hg);

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  void initializeGainCacheEntryForNode(const PartitionedHypergraph&,
                                       const HypernodeID&) {
    // Do nothing
  }

  // ! Returns whether the block is adjacent to the node
  bool blockIsAdjacent(const HypernodeID, const PartitionID) const {
    return true;
  }

  IteratorRange<AdjacentBlocksIterator> adjacentBlocks(const HypernodeID) const {
    // We do not maintain the adjacent blocks of a node in this gain cache.
    // We therefore return an iterator over all blocks here
    return integer_range(_current_k);
  }

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  void verifyAll(const PartitionedHypergraph& partitioned_hg) {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    for (HypernodeID u = 0; u < partitioned_hg.initialNumNodes(); ++u) {
      if (partitioned_hg.nodeIsEnabled(u)) {
        ASSERT(_gain_cache[penalty_index(u)].load(std::memory_order_relaxed) == recomputePenaltyWeight(partitioned_hg, u),
          V(u) << V(_gain_cache[penalty_index(u)].load(std::memory_order_relaxed)) << V(recomputePenaltyWeight(partitioned_hg, u)));
        for (PartitionID to = 0; to < _k; ++to) {
          ASSERT(_gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed) == recomputeBenefitWeight(partitioned_hg, u, to),
            V(u) << V(to) << V(_gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed)) << V(recomputeBenefitWeight(partitioned_hg, u, to)));
        }
      }
    }
  }

  // ! Recomputes the penalty term entry in the gain cache
  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  void recomputeInvalidTerms(const PartitionedHypergraph& partitioned_hg,
                             const HypernodeID u) {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    _gain_cache[penalty_index(u)].store(
    recomputePenaltyWeight(partitioned_hg, u), std::memory_order_relaxed);

    for (PartitionID p = 0; p < _k; ++p) {
      ASSERT((ApproxEqual{_gain_cache[benefit_index(u, p)].load(std::memory_order_relaxed), recomputeBenefitWeight(partitioned_hg, u, p)}));
    }
  }

  // ####################### Delta Gain Update #######################

  // ! This function returns true if the corresponding syncronized edge update triggers
  // ! a gain cache update.
  static bool triggersDeltaGainUpdate(const SynchronizedEdgeUpdate& sync_update);

  // ! The partitioned (hyper)graph call this function when its updates its internal
  // ! data structures before calling the delta gain update function. The partitioned
  // ! (hyper)graph holds a lock for the corresponding (hyper)edge when calling this
  // ! function. Thus, it is guaranteed that no other thread will modify the hyperedge.
  template<typename PartitionedHypergraph>
  void notifyBeforeDeltaGainUpdate(const PartitionedHypergraph&, const SynchronizedEdgeUpdate&) {
    // Do nothing
  }

  // ! This functions implements the delta gain updates for the cut metric.
  // ! When moving a node from its current block from to a target block to, we iterate
  // ! over its incident hyperedges and update their pin count values. After each pin count
  // ! update, we call this function to update the gain cache to changes associated with
  // ! corresponding hyperedge.
  template<typename PartitionedHypergraph>
  void deltaGainUpdate(const PartitionedHypergraph& partitioned_hg,
                       const SynchronizedEdgeUpdate& sync_update);

  // ####################### Uncontraction #######################

  // ! This function implements the gain cache update after an uncontraction that restores node v in
  // ! hyperedge he. After the uncontraction node u and v are contained in hyperedge he.
  template<typename PartitionedHypergraph>
  void uncontractUpdateAfterRestore(const PartitionedHypergraph& partitioned_hg,
                                    const HypernodeID u,
                                    const HypernodeID v,
                                    const HyperedgeID he,
                                    const HypernodeID pin_count_in_part_after);

  // ! This function implements the gain cache update after an uncontraction that replaces u with v in
  // ! hyperedge he. After the uncontraction only node v is contained in hyperedge he.
  template<typename PartitionedHypergraph>
  void uncontractUpdateAfterReplacement(const PartitionedHypergraph& partitioned_hg,
                                        const HypernodeID u,
                                        const HypernodeID v,
                                        const HyperedgeID he);

  // ! This function is called after restoring a single-pin hyperedge. The function assumes that
  // ! u is the only pin of the corresponding hyperedge, while block_of_u is its corresponding block ID.
  void restoreSinglePinHyperedge(const HypernodeID,
                                 const PartitionID,
                                 const HyperedgeWeight) {
    // Do nothing here
  }

  // ! This function is called after restoring a net that became identical to another due to a contraction.
  template<typename PartitionedHypergraph>
  void restoreIdenticalHyperedge(const PartitionedHypergraph&,
                                 const HyperedgeID) {
    // Do nothing
  }

  // ! Notifies the gain cache that all uncontractions of the current batch are completed.
  void batchUncontractionsCompleted() {
    // Do nothing
  }

  // ####################### Only for Testing #######################

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight recomputePenaltyWeight(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    const PartitionID block_of_u = partitioned_hg.partID(u);
    HyperedgeWeight penalty = 0;
    for (HyperedgeID e : partitioned_hg.incidentEdges(u)) {
      const HypernodeID edge_size = partitioned_hg.edgeSize(e);
      if (edge_size == 1) {
        continue;
      }
      const HypernodeID pin_count = partitioned_hg.pinCountInPart(e, block_of_u);
      if (pin_count == edge_size) {
        penalty += partitioned_hg.edgeWeight(e);
      } else if (pin_count == 1) {
        penalty -= partitioned_hg.edgeWeight(e);
      }
    }
    return penalty;
  }

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight recomputeBenefitWeight(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u,
                                       const PartitionID to) const {
    HyperedgeWeight benefit = 0;
    for (HyperedgeID e : partitioned_hg.incidentEdges(u)) {
      const HypernodeID edge_size = partitioned_hg.edgeSize(e);
      if (edge_size == 1) {
        continue;
      }
      const HypernodeID pin_count = partitioned_hg.pinCountInPart(e, to);
      if (pin_count == edge_size - 1) {
        benefit -= partitioned_hg.edgeWeight(e);
      } else if (pin_count == 0) {
        benefit += partitioned_hg.edgeWeight(e);
      }
    }
    return benefit;
  }

  void changeNumberOfBlocks(const PartitionID new_k) {
    ASSERT(new_k <= _k);
    _current_k = new_k;
  }

  template<typename PartitionedHypergraph>
  bool verifyTrackedAdjacentBlocksOfNodes(const PartitionedHypergraph&) const {
    // Gain cache does not track adjacent blocks of node
    return true;
  }

 protected:
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight blockCut(const PartitionID p) const {
    return (*_block_cuts)[p].load(std::memory_order_relaxed);
  }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight penaltyWeight(const HypernodeID u) const {
    return _gain_cache[penalty_index(u)].load(std::memory_order_relaxed);
  }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight benefitWeight(const HypernodeID u, const PartitionID to) const {
    return _gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed);
  }

  // ! Indicate whether or not the gain cache is initialized
  bool _is_initialized;

  const vec<CAtomic<HyperedgeWeight>>* _block_cuts;

 private:
  friend class BlockCutDeltaGainCacheBase;

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  size_t penalty_index(const HypernodeID u) const {
    return size_t(u) * ( _k + 1 );
  }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  size_t benefit_index(const HypernodeID u, const PartitionID p) const {
    return size_t(u) * ( _k + 1 )  + p + 1;
  }

  // ! Allocates the memory required to store the gain cache
  void allocateGainTable(const HypernodeID num_nodes,
                         const PartitionID k) {
    if (_gain_cache.size() == 0 && k != kInvalidPartition) {
      _k = k;
      _current_k = k;
      _gain_cache.resize(
        "Refinement", "gain_cache", num_nodes * size_t(_k + 1), true);
    }
  }

  // ! Initializes the benefit and penalty terms for a node u
  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  void initializeGainCacheEntryForNode(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u,
                                       vec<Gain>& benefit_aggregator);

  bool nodeGainAssertions(const HypernodeID u, const PartitionID p) const {
    if ( p == kInvalidPartition || p >= _k ) {
      LOG << "Invalid block ID (Node" << u << "is part of block" << p
          << ", but valid block IDs must be in the range [ 0," << _k << "])";
      return false;
    }
    if ( benefit_index(u, p) >= _gain_cache.size() ) {
      LOG << "Access to gain cache would result in an out-of-bounds access ("
          << "Benefit Index =" << benefit_index(u, p)
          << ", Gain Cache Size =" << _gain_cache.size() << ")";
      return false;
    }
    return true;
  }


  // ! Number of blocks
  PartitionID _k;
  PartitionID _current_k;

  // ! Array of size |V| * (k + 1), which stores the benefit and penalty terms of each node.
  ds::Array< CAtomic<HyperedgeWeight> > _gain_cache;
};

class BlockCutDeltaGainCacheBase {

  using AdjacentBlocksIterator = typename BlockCutGainCacheBase::AdjacentBlocksIterator;

 public:
  static constexpr bool requires_connectivity_set = false;

  // ####################### Initialize & Reset #######################

  template <typename DeltaPartitionedHypergraph>
  void initialize(const DeltaPartitionedHypergraph& dphg, const size_t size) {
    _gain_cache_delta.initialize(size);
    _block_cut_deltas = &dphg.partSumCutEdgeWeightDeltas();
  }

  void clear() {
    _gain_cache_delta.clear();
  }

  void dropMemory() {
    _gain_cache_delta.freeInternalData();
  }

  size_t size_in_bytes() const {
    return _gain_cache_delta.size_in_bytes();
  }

  // ####################### Gain Computation #######################

  // ! Returns whether the block is adjacent to the node
  bool blockIsAdjacent(const HypernodeID hn, const PartitionID block) const {
    return _gain_cache.blockIsAdjacent(hn, block);
  }

  // ! Returns an iterator over the adjacent blocks of a node
  IteratorRange<AdjacentBlocksIterator> adjacentBlocks(const HypernodeID hn) const {
    return _gain_cache.adjacentBlocks(hn);
  }

 // ####################### Delta Gain Update #######################

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  void deltaGainUpdate(const PartitionedHypergraph& partitioned_hg,
                       const SynchronizedEdgeUpdate& sync_update) {
    ASSERT(sync_update.moved_node != kInvalidHypernode);

    const HypernodeID edge_size = sync_update.edge_size;
    if (edge_size == 1) {
        return;
    }

    const HyperedgeID he = sync_update.he;
    const PartitionID from = sync_update.from;
    const PartitionID to = sync_update.to;
    const HyperedgeWeight edge_weight = sync_update.edge_weight;
    const HypernodeID pin_count_in_from_part_after = sync_update.pin_count_in_from_part_after;
    const HypernodeID pin_count_in_to_part_after = sync_update.pin_count_in_to_part_after;

    if (pin_count_in_from_part_after == 1) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            if (partitioned_hg.partID(u) == from) {
                _gain_cache_delta[_gain_cache.penalty_index(u)] -= edge_weight;
            }
        }
    } else if (pin_count_in_from_part_after == 0) {
        _gain_cache_delta[_gain_cache.penalty_index(sync_update.moved_node)] += edge_weight;
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            _gain_cache_delta[_gain_cache.benefit_index(u, from)] += edge_weight;
        }
    }

    if (pin_count_in_to_part_after == 1) {
        _gain_cache_delta[_gain_cache.penalty_index(sync_update.moved_node)] -= edge_weight;
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            _gain_cache_delta[_gain_cache.benefit_index(u, to)] -= edge_weight;
        }
    } else if (pin_count_in_to_part_after == 2) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            if (partitioned_hg.partID(u) == to && u != sync_update.moved_node) {
                _gain_cache_delta[_gain_cache.penalty_index(u)] += edge_weight;
            }
        }
    }

    if (pin_count_in_from_part_after == edge_size - 1) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            _gain_cache_delta[_gain_cache.penalty_index(u)] -= edge_weight;
            _gain_cache_delta[_gain_cache.benefit_index(u, from)] -= edge_weight;
        }
    } else if (pin_count_in_from_part_after == edge_size - 2) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            _gain_cache_delta[_gain_cache.benefit_index(u, from)] += edge_weight;
        }
    }

    if (pin_count_in_to_part_after == edge_size) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
          _gain_cache_delta[_gain_cache.penalty_index(u)] += edge_weight;
          _gain_cache_delta[_gain_cache.benefit_index(u, to)] += edge_weight;
        }
    } else if (pin_count_in_to_part_after == edge_size - 1) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            _gain_cache_delta[_gain_cache.benefit_index(u, to)] -= edge_weight;
        }
    }
  }

 // ####################### Miscellaneous #######################

  void memoryConsumption(utils::MemoryTreeNode* parent) const {
    ASSERT(parent);
    utils::MemoryTreeNode* gain_cache_delta_node = parent->addChild("Delta Gain Cache");
    gain_cache_delta_node->updateSize(size_in_bytes());
  }

 protected:
  BlockCutDeltaGainCacheBase(const BlockCutGainCacheBase& gain_cache) :
    _gain_cache(gain_cache),
    _gain_cache_delta() { }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight blockCut(const PartitionID p) const {
    return _gain_cache.blockCut(p) + (*_block_cut_deltas)[p];
  }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight penaltyWeight(const HypernodeID u) const {
    const HyperedgeWeight* penalty_delta =
      _gain_cache_delta.get_if_contained(_gain_cache.penalty_index(u));
    return _gain_cache.penaltyWeight(u) + ( penalty_delta ? *penalty_delta : 0 );
  }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight benefitWeight(const HypernodeID u, const PartitionID to) const {
    ASSERT(to != kInvalidPartition && to < _gain_cache._k);
    const HyperedgeWeight* benefit_delta =
      _gain_cache_delta.get_if_contained(_gain_cache.benefit_index(u, to));
    return _gain_cache.benefitWeight(u, to) + ( benefit_delta ? *benefit_delta : 0 );
  }

  const vec<CAtomic<HyperedgeWeight>>* blockCuts() const {
    return _gain_cache._block_cuts;
  }

  const vec< HyperedgeWeight >* _block_cut_deltas;

 private:
  const BlockCutGainCacheBase& _gain_cache;

  ds::DynamicFlatMap<size_t, HyperedgeWeight> _gain_cache_delta;
};

}  // namespace mt_kahypar
