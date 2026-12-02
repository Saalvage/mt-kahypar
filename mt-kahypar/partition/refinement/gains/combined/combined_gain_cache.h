/*******************************************************************************
 * MIT License
 *
 * This file is part of Mt-KaHyPar.
 *
 * Copyright (C) 2023 Tobias Heuer <tobias.heuer@kit.edu>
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

#include "mt-kahypar/partition/context_enum_classes.h"
#include "mt-kahypar/datastructures/hypergraph_common.h"
#include "mt-kahypar/datastructures/synchronized_edge_update.h"
#include "mt-kahypar/datastructures/array.h"
#include "mt-kahypar/datastructures/sparse_map.h"
#include "mt-kahypar/parallel/atomic_wrapper.h"
#include "mt-kahypar/macros.h"
#include "mt-kahypar/utils/range.h"
#include "mt-kahypar/utils/quadratic_delta.h"
#include "mt-kahypar/partition/context.h"
#include "mt-kahypar/utils/delta_vector.h"

namespace mt_kahypar {

/**
 * The gain cache stores the gain values for all possible node moves for the cut metric.
 *
 * For a weighted hypergraph H = (V,E,c,w), the cut metric is defined as follows
 * connectivity(H) := \sum_{e \in cut(E)} w(e).
 *
 * The gain of moving a node u from its current block V_i to a target block V_j can be expressed as follows
 * g(u, V_j) := g(u, V_j) := w({ e \in I(u) | pin_count(e, V_j) = |e| - 1 }) - w({ e \in I(u) | pin_count(e, V_i) = |e| }).
 * Moving node u from V_i to V_j, removes all nets e \in I(u) from the cut where pin_cout(e, V_j) = |e| - 1,
 * but makes it a cut hyperedge if pin_count(e, V_i) = |e|.
 *
 * We call the first term in the equation the benefit term b(u, V_j) and the second the penalty term p(u).
 * Our gain cache stores and maintains these entries for each node and block.
 * Thus, the gain cache stores k + 1 entries per node.
*/
class CombinedGainCache {

  static constexpr HyperedgeID HIGH_DEGREE_THRESHOLD = ID(100000);

  using AdjacentBlocksIterator = IntegerIterator<PartitionID>;

 public:

  static constexpr GainPolicy TYPE = GainPolicy::combined;
  static constexpr bool requires_notification_before_update = false;
  static constexpr bool initializes_gain_cache_entry_after_batch_uncontractions = false;
  static constexpr bool invalidates_entries = true; // TODO: ?

  CombinedGainCache() :
    _is_initialized(false),
    _k(kInvalidPartition),
    _current_k(kInvalidPartition),
    _gain_cache() { }

  CombinedGainCache(const Context&) :
    _is_initialized(false),
    _k(kInvalidPartition),
    _current_k(kInvalidPartition),
    _gain_cache() { }

  CombinedGainCache(const CombinedGainCache&) = delete;
  CombinedGainCache & operator= (const CombinedGainCache &) = delete;

  CombinedGainCache(CombinedGainCache&& other) = default;
  CombinedGainCache & operator= (CombinedGainCache&& other) = default;

  // ####################### Initialization #######################

  bool isInitialized() const {
    return _is_initialized;
  }

  void reset(HypernodeID /*num_nodes*/, const bool run_parallel = true) {
    unused(run_parallel);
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

  // ####################### Gain Computation #######################

  // ! Returns the penalty term of node u.
  // ! More formally, p(u) := (w(I(u)) - w({ e \in I(u) | pin_count(e, V_i) = |e| })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains penaltyTerm(const HypernodeID u,
                              const PartitionID from) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    delta_vector vec(_edge_weight_sum_per_partition);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(from, _gain_cache[penalty_index(u)].load(std::memory_order_relaxed));
    HyperedgeWeight new_max = vec.max();
    auto bottleneck_part = -(prev_max - new_max);

    auto l2_part = quadratic_delta((*_edge_weight_sum_per_partition)[from].load(std::memory_order_relaxed), _gain_cache[penalty_index(u)].load(std::memory_order_relaxed));
    return {bottleneck_part, l2_part};
  }

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  void recomputeAll(const PartitionedHypergraph& partitioned_hg);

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
      _gain_cache[benefit_index(u, p)].store(
      recomputeBenefitWeight(partitioned_hg, u, p), std::memory_order_relaxed);
    }
  }

  // ! Returns the benefit term for moving node u to block to.
  // ! More formally, b(u, V_j) := w({ e \in I(u) | pin_count(e, V_j) = |e| - 1 })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains benefitTerm(const HypernodeID u, const PartitionID to) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    delta_vector vec(_edge_weight_sum_per_partition);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, _gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed));
    HyperedgeWeight new_max = vec.max();
    auto bottleneck_part = prev_max - new_max;
    auto l2_part = -quadratic_delta((*_edge_weight_sum_per_partition)[to].load(std::memory_order_relaxed), _gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed));
    return {bottleneck_part, l2_part};
  }

  // ! Returns the gain of moving node u from its current block to a target block V_j.
  // ! More formally, g(u, V_j) := b(u, V_j) - p(u).
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains gain(const HypernodeID u,
                       const PartitionID from,
                       const PartitionID to ) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    delta_vector vec(_edge_weight_sum_per_partition);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, _gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed));
    vec.add_at(from, _gain_cache[penalty_index(u)].load(std::memory_order_relaxed));
    HyperedgeWeight new_max = vec.max();
    auto bottleneck_part = prev_max - new_max;
    auto l2_part = -quadratic_delta((*_edge_weight_sum_per_partition)[to].load(std::memory_order_relaxed), _gain_cache[benefit_index(u, to)].load(std::memory_order_relaxed))
      - quadratic_delta((*_edge_weight_sum_per_partition)[from].load(std::memory_order_relaxed), _gain_cache[penalty_index(u)].load(std::memory_order_relaxed));
    return {bottleneck_part, l2_part};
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
  CombinedGains recomputePenaltyTerm(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u) const {
    delta_vector vec(partitioned_hg);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(partitioned_hg.partID(u), recomputePenaltyWeight(partitioned_hg, u));
    HyperedgeWeight new_max = vec.max();
    auto bottleneck_part =  -(prev_max - new_max);
    auto l2_part = quadratic_delta(partitioned_hg.partSumCutEdgeWeight(partitioned_hg.partID(u)),
      recomputePenaltyWeight(partitioned_hg, u));
    return {bottleneck_part, l2_part};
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

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains recomputeBenefitTerm(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u,
                                       const PartitionID to) const {
    delta_vector vec(partitioned_hg);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, recomputeBenefitWeight(partitioned_hg, u, to));
    HyperedgeWeight new_max = vec.max();
    auto bottleneck_part = prev_max - new_max;
    auto l2_part = -quadratic_delta(partitioned_hg.partSumCutEdgeWeight(to),
      recomputeBenefitWeight(partitioned_hg, u, to));
    return {bottleneck_part, l2_part};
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

 private:
  friend class DeltaCombinedGainCache;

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


  // ! Indicate whether or not the gain cache is initialized
  bool _is_initialized;

  // ! Number of blocks
  PartitionID _k;
  PartitionID _current_k;

  // ! Array of size |V| * (k + 1), which stores the benefit and penalty terms of each node.
  ds::Array< CAtomic<HyperedgeWeight> > _gain_cache;

  const vec<CAtomic<HyperedgeWeight>>* _edge_weight_sum_per_partition;
};

/**
 * In our FM algorithm, the different local searches perform nodes moves locally not visible for other
 * threads. The delta gain cache stores these local changes relative to the shared
 * gain cache. For example, the penalty term can be computed as follows
 * p'(u) := p(u) + Δp(u)
 * where p(u) is the penalty term stored in the shared gain cache and Δp(u) is the penalty term stored in
 * the delta gain cache after performing some moves locally. To maintain Δp(u) and Δb(u,V_j), we use a hash
 * table that only stores entries affected by a gain cache update.
*/
class DeltaCombinedGainCache {

  using AdjacentBlocksIterator = typename CombinedGainCache::AdjacentBlocksIterator;

 public:
  static constexpr bool requires_connectivity_set = false;

  DeltaCombinedGainCache(const CombinedGainCache& gain_cache) :
    _gain_cache(gain_cache),
    _gain_cache_delta() { }

  // ####################### Initialize & Reset #######################

  template <typename DeltaPartitionedHypergraph>
  void initialize(const DeltaPartitionedHypergraph& dphg, const size_t size) {
    _gain_cache_delta.initialize(size);
    _delta_edge_weight_sum_per_partition = &dphg.partSumCutEdgeWeightDeltas();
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

  // ! Returns the penalty term of node u.
  // ! More formally, p(u) := (w(I(u)) - w({ e \in I(u) | pin_count(e, V_i) = |e| })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains penaltyTerm(const HypernodeID u,
                              const PartitionID from) const {
    delta_vector vec(_gain_cache._edge_weight_sum_per_partition);
    for (std::size_t i = 0; i < _delta_edge_weight_sum_per_partition->size(); ++i) {
      vec.add_at(i, (*_delta_edge_weight_sum_per_partition)[i]);
    }
    HyperedgeWeight prev_max = vec.max();
    const HyperedgeWeight* penalty_delta =
      _gain_cache_delta.get_if_contained(_gain_cache.penalty_index(u));
    vec.add_at(from, _gain_cache._gain_cache[_gain_cache.penalty_index(u)].load(std::memory_order_relaxed) + ( penalty_delta ? *penalty_delta : 0 ));
    HyperedgeWeight new_max = vec.max();

    auto bottleneck_part = -(prev_max - new_max);

    auto l2_part = quadratic_delta((*_gain_cache._edge_weight_sum_per_partition)[from].load(std::memory_order_relaxed) + (*_delta_edge_weight_sum_per_partition)[from],
        _gain_cache._gain_cache[_gain_cache.penalty_index(u)].load(std::memory_order_relaxed) + ( penalty_delta ? *penalty_delta : 0 ));

    return {bottleneck_part, l2_part};
  }

  // ! Returns the benefit term for moving node u to block to.
  // ! More formally, b(u, V_j) := w({ e \in I(u) | pin_count(e, V_j) = |e| - 1 })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains benefitTerm(const HypernodeID u, const PartitionID to) const {
    ASSERT(to != kInvalidPartition && to < _gain_cache._k);
    delta_vector vec(_gain_cache._edge_weight_sum_per_partition);
    for (std::size_t i = 0; i < _delta_edge_weight_sum_per_partition->size(); ++i) {
      vec.add_at(i, (*_delta_edge_weight_sum_per_partition)[i]);
    }
    HyperedgeWeight prev_max = vec.max();
    const HyperedgeWeight* benefit_delta =
      _gain_cache_delta.get_if_contained(_gain_cache.benefit_index(u, to));
    vec.add_at(to, _gain_cache._gain_cache[_gain_cache.benefit_index(u, to)].load(std::memory_order_relaxed) + ( benefit_delta ? *benefit_delta : 0 ));
    HyperedgeWeight new_max = vec.max();

    auto bottleneck_part = prev_max - new_max;

    auto l2_part = -quadratic_delta((*_gain_cache._edge_weight_sum_per_partition)[to].load(std::memory_order_relaxed) + (*_delta_edge_weight_sum_per_partition)[to],
        _gain_cache._gain_cache[_gain_cache.benefit_index(u, to)].load(std::memory_order_relaxed) + ( benefit_delta ? *benefit_delta : 0 ));

    return {bottleneck_part, l2_part};
  }

  // ! Returns the gain of moving node u from its current block to a target block V_j.
  // ! More formally, g(u, V_j) := b(u, V_j) - p(u).
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  CombinedGains gain(const HypernodeID u,
                       const PartitionID from,
                       const PartitionID to ) const {
    delta_vector vec(_gain_cache._edge_weight_sum_per_partition);
    for (std::size_t i = 0; i < _delta_edge_weight_sum_per_partition->size(); ++i) {
      vec.add_at(i, (*_delta_edge_weight_sum_per_partition)[i]);
    }

    HyperedgeWeight prev_max = vec.max();

    const HyperedgeWeight* penalty_delta =
      _gain_cache_delta.get_if_contained(_gain_cache.penalty_index(u));
    vec.add_at(from, _gain_cache._gain_cache[_gain_cache.penalty_index(u)].load(std::memory_order_relaxed) + ( penalty_delta ? *penalty_delta : 0 ));

    const HyperedgeWeight* benefit_delta =
      _gain_cache_delta.get_if_contained(_gain_cache.benefit_index(u, to));
    vec.add_at(to, _gain_cache._gain_cache[_gain_cache.benefit_index(u, to)].load(std::memory_order_relaxed) + ( benefit_delta ? *benefit_delta : 0 ));

    HyperedgeWeight new_max = vec.max();
    auto bottleneck_part = prev_max - new_max;

    auto l2_part = -quadratic_delta((*_gain_cache._edge_weight_sum_per_partition)[to].load(std::memory_order_relaxed) + (*_delta_edge_weight_sum_per_partition)[to],
        _gain_cache._gain_cache[_gain_cache.benefit_index(u, to)].load(std::memory_order_relaxed) + ( benefit_delta ? *benefit_delta : 0 ))
      - quadratic_delta((*_gain_cache._edge_weight_sum_per_partition)[from].load(std::memory_order_relaxed) + (*_delta_edge_weight_sum_per_partition)[from],
          _gain_cache._gain_cache[_gain_cache.penalty_index(u)].load(std::memory_order_relaxed) + ( penalty_delta ? *penalty_delta : 0 ));

    return {bottleneck_part, l2_part};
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

 private:
  const CombinedGainCache& _gain_cache;

  // ! Stores the delta of each locally touched gain cache entry
  // ! relative to the gain cache in '_phg'
  ds::DynamicFlatMap<size_t, HyperedgeWeight> _gain_cache_delta;
  const vec< HyperedgeWeight >* _delta_edge_weight_sum_per_partition;
};

}  // namespace mt_kahypar
