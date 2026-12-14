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

#include <utility>

#include "mt-kahypar/datastructures/hypergraph_common.h"
#include "mt-kahypar/macros.h"
#include "mt-kahypar/partition/refinement/gains/soed/soed_rollback.h"
#include "mt-kahypar/utils/quadratic_delta.h"

namespace mt_kahypar {

/**
 * In our FM algorithm, we recompute the gain values of all node moves in the global move sequence
 * M := <m_1, ..., m_l> in parallel (see global_rollback.h).
 * Each node move m_i is of the form (u, V_i, V_j), which means that
 * node u is moved from block V_i to block V_j. Each node in this sequence is moved at most once.
 * Moreover, we assume that all node moves with an index < i are performed before m_i.
 *
 * For Lp (and also related block-cut based metrics) it is not feasible to attribute gains to individual hyperedges.
 * We therefore track the changes to the block cuts and calculate the gains from them later.
*/
class L2Rollback : public SoedRollback {
 public:
  static constexpr bool uses_block_cut_rollback = true;

  template<typename PartitionedHypergraph>
  static std::pair<HyperedgeWeight, HyperedgeWeight> blockCutDeltas(const PartitionedHypergraph& phg,
                                                                    const HyperedgeID e,
                                                                    const MoveID m_id,
                                                                    const Move& m,
                                                                    const vec<RecalculationData>& r) {
    const HyperedgeWeight edge_weight = phg.edgeWeight(e);
    const HypernodeID edge_size = phg.edgeSize(e);
    const auto& [from_cut, from_km1] = r[m.from];
    const auto& [to_cut, to_km1] = r[m.to];
    // See soed_rollback.h for details
    const bool has_km1_benefit = from_km1.last_out == m_id && from_km1.first_in > m_id && from_km1.remaining_pins == 0;
    const bool has_cut_penalty = from_cut.first_out == m_id && from_cut.last_in < m_id &&
      phg.pinCountInPart(e, m.from) + from_cut.moved_out == edge_size;
    const bool has_km1_penalty = to_km1.first_in == m_id && to_km1.last_out < m_id && to_km1.remaining_pins == 0;
    const bool has_cut_benefit = to_cut.last_in == m_id && to_cut.first_out > m_id &&
      phg.pinCountInPart(e, m.to) + to_cut.moved_out == edge_size;
    return { (has_cut_penalty - has_km1_benefit) * edge_weight, (has_km1_penalty - has_cut_benefit) * edge_weight };
  }

  template<typename PartitionedHypergraph>
  static void computeGains(const PartitionedHypergraph& phg,
                           const vec<std::pair<HyperedgeWeight, HyperedgeWeight>>& block_cut_deltas,
                           vec<Move>& moves) {
    PooledVector<HyperedgeWeight> block_cuts(phg.k());
    for (PartitionID i = 0; i < phg.k(); ++i) {
      block_cuts[i] = phg.partSumCutEdgeWeight(i);
    }
    for (size_t i = block_cut_deltas.size(); i > 0; --i) {
      Move& m = moves[i - 1];
      if (m.isValid()) {  // skip locally reverted moves
        const auto& [from_delta, to_delta] = block_cut_deltas[i - 1];
        m.gain = quadratic_delta(block_cuts[m.from], -from_delta) + quadratic_delta(block_cuts[m.to], -to_delta);
        block_cuts[m.from] -= from_delta;
        block_cuts[m.to] -= to_delta;
      }
    }
  }
};

}  // namespace mt_kahypar
