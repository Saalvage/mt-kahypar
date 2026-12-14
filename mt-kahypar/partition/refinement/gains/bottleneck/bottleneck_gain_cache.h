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

#include "mt-kahypar/partition/context_enum_classes.h"
#include "mt-kahypar/datastructures/hypergraph_common.h"
#include "mt-kahypar/macros.h"
#include "mt-kahypar/partition/refinement/gains/block_cut_gain_cache_base.h"
#include "mt-kahypar/utils/delta_vector.h"

namespace mt_kahypar {

class BottleneckGainCache : public BlockCutGainCacheBase {

 public:
  static constexpr GainPolicy TYPE = GainPolicy::bottleneck;
  static constexpr bool requires_bottleneck_change = true;

  using BlockCutGainCacheBase::BlockCutGainCacheBase;

  // ! Returns the penalty term of node u.
  // ! More formally, p(u) := (w(I(u)) - w({ e \in I(u) | pin_count(e, V_i) = |e| })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight penaltyTerm(const HypernodeID u,
                              const PartitionID from) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    delta_vector vec(_block_cuts);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(from, penaltyWeight(u));
    HyperedgeWeight new_max = vec.max();
    return -(prev_max - new_max);
  }

  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight isolatedBlockGain(const HypernodeID u, PartitionID from, PartitionID empty_block) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    return -gain(u, from, empty_block);
  }

  // ! Returns the benefit term for moving node u to block to.
  // ! More formally, b(u, V_j) := w({ e \in I(u) | pin_count(e, V_j) = |e| - 1 })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight benefitTerm(const HypernodeID u, const PartitionID to) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    delta_vector vec(_block_cuts);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, benefitWeight(u, to));
    HyperedgeWeight new_max = vec.max();
    return prev_max - new_max;
  }

  // ! Returns the gain of moving node u from its current block to a target block V_j.
  // ! More formally, g(u, V_j) := b(u, V_j) - p(u).
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight gain(const HypernodeID u,
                       const PartitionID from,
                       const PartitionID to ) const {
    ASSERT(_is_initialized, "Gain cache is not initialized");
    delta_vector vec(_block_cuts);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, benefitWeight(u, to));
    vec.add_at(from, penaltyWeight(u));
    HyperedgeWeight new_max = vec.max();
    return prev_max - new_max;
  }

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight recomputePenaltyTerm(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u) const {
    delta_vector vec(partitioned_hg);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(partitioned_hg.partID(u), recomputePenaltyWeight(partitioned_hg, u));
    HyperedgeWeight new_max = vec.max();
    return -(prev_max - new_max);
  }

  template<typename PartitionedHypergraph>
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight recomputeBenefitTerm(const PartitionedHypergraph& partitioned_hg,
                                       const HypernodeID u,
                                       const PartitionID to) const {
    delta_vector vec(partitioned_hg);
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, recomputeBenefitWeight(partitioned_hg, u, to));
    HyperedgeWeight new_max = vec.max();
    return prev_max - new_max;
  }
};

class DeltaBottleneckGainCache : public BlockCutDeltaGainCacheBase {

 public:
  DeltaBottleneckGainCache(const BottleneckGainCache& gain_cache) :
    BlockCutDeltaGainCacheBase(gain_cache) { }

  // ! Returns the penalty term of node u.
  // ! More formally, p(u) := (w(I(u)) - w({ e \in I(u) | pin_count(e, V_i) = |e| })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight penaltyTerm(const HypernodeID u,
                              const PartitionID from) const {
    delta_vector vec = deltaBlockCuts();
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(from, penaltyWeight(u));
    HyperedgeWeight new_max = vec.max();
    return -(prev_max - new_max);
  }

  // ! Returns the benefit term for moving node u to block to.
  // ! More formally, b(u, V_j) := w({ e \in I(u) | pin_count(e, V_j) = |e| - 1 })
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight benefitTerm(const HypernodeID u, const PartitionID to) const {
    delta_vector vec = deltaBlockCuts();
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, benefitWeight(u, to));
    HyperedgeWeight new_max = vec.max();
    return prev_max - new_max;
  }

  // ! Returns the gain of moving node u from its current block to a target block V_j.
  // ! More formally, g(u, V_j) := b(u, V_j) - p(u).
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  HyperedgeWeight gain(const HypernodeID u,
                       const PartitionID from,
                       const PartitionID to ) const {
    delta_vector vec = deltaBlockCuts();
    HyperedgeWeight prev_max = vec.max();
    vec.add_at(to, benefitWeight(u, to));
    vec.add_at(from, penaltyWeight(u));
    HyperedgeWeight new_max = vec.max();
    return prev_max - new_max;
  }

 private:
  MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
  delta_vector deltaBlockCuts() const {
    delta_vector vec(blockCuts());
    for (size_t i = 0; i < _block_cut_deltas->size(); ++i) {
      vec.add_at(i, (*_block_cut_deltas)[i]);
    }
    return vec;
  }
};

}  // namespace mt_kahypar
