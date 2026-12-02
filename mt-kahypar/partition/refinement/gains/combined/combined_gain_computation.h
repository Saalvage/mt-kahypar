/*******************************************************************************
 * MIT License
 *
 * This file is part of Mt-KaHyPar.
 *
 * Copyright (C) 2019 Tobias Heuer <tobias.heuer@kit.edu>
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

#include "mt-kahypar/partition/refinement/gains/gain_computation_base.h"
#include "mt-kahypar/partition/refinement/gains/combined/combined_attributed_gains.h"
#include "mt-kahypar/datastructures/sparse_map.h"
#include "mt-kahypar/partition/refinement/gains/bottleneck/bottleneck_gain_computation.h"
#include "mt-kahypar/partition/refinement/gains/l2/l2_gain_computation.h"

namespace mt_kahypar {

class CombinedGainComputation : public GainComputationBase<CombinedGainComputation, CombinedAttributedGains> {
  using Base = GainComputationBase<CombinedGainComputation, CombinedAttributedGains>;

  static constexpr bool enable_heavy_assert = false;

  BottleneckGainComputation _bottleneck;
  L2GainComputation _l2;

 public:
  using RatingMap = typename Base::RatingMap;

  static constexpr bool is_independent_of_block = true;

  CombinedGainComputation(const Context& context,
                     bool disable_randomization = false) :
    Base(context, disable_randomization),
    _bottleneck(context, disable_randomization),
    _l2(context, disable_randomization) { }

  // The concept of first computing an isolated block gain does not work for the L2 metric, as the isolated block would
  // contribute a new addend to the total metric which is never equal to a move to a non-empty block.
  template<typename PartitionedHypergraph>
  void precomputeGains(const PartitionedHypergraph& phg,
                       const HypernodeID hn,
                       RatingMap& tmp_scores,
                       CombinedGains& isolated_block_gain,
                       const bool) {
    ASSERT(tmp_scores.size() == 0, "Rating map not empty");
    BottleneckGainComputation::RatingMap bottleneck_scores{phg.k()};
    HyperedgeWeight bottleneck_isolated_gain;
    _bottleneck.precomputeGains(phg, hn, bottleneck_scores, bottleneck_isolated_gain, false);
    L2GainComputation::RatingMap l2_scores{phg.k()};
    HyperedgeWeight l2_isolated_gain;
    _l2.precomputeGains(phg, hn, l2_scores, l2_isolated_gain, false);
    isolated_block_gain = {bottleneck_isolated_gain, l2_isolated_gain};
    for (auto [to, score] : bottleneck_scores) {
      tmp_scores[to] = CombinedGains{score, 0.};
    }
    for (auto [to, score] : l2_scores) {
      tmp_scores[to] += CombinedGains{0., score};
    }
  }

  // ! Computes only the gain (cut increase) for moving out of the current block.
  template<typename PartitionedHypergraph>
  static CombinedGains computeIsolatedBlockGain(const PartitionedHypergraph& phg, const HypernodeID hn) {
    return {BottleneckGainComputation::computeIsolatedBlockGain(phg, hn), L2GainComputation::computeIsolatedBlockGain(phg, hn)};
  }

  CombinedGains gain(const CombinedGains to_score,
                       const CombinedGains isolated_block_gain) {
    return isolated_block_gain - to_score;
  }

  void changeNumberOfBlocksImpl(const PartitionID) {
    // Do nothing
  }
};
}  // namespace mt_kahypar
