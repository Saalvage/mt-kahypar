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

#include <algorithm>

#include "mt-kahypar/datastructures/hypergraph_common.h"
#include "mt-kahypar/macros.h"
#include "mt-kahypar/partition/refinement/gains/cut/cut_rollback.h"
#include "mt-kahypar/partition/refinement/gains/km1/km1_rollback.h"

namespace mt_kahypar {

/**
 * In our FM algorithm, we recompute the gain values of all node moves in the global move sequence
 * M := <m_1, ..., m_l> in parallel (see global_rollback.h).
 * Each node move m_i is of the form (u, V_i, V_j), which means that
 * node u is moved from block V_i to block V_j. Each node in this sequence is moved at most once.
 * Moreover, we assume that all node moves with an index < i are performed before m_i.
 *
 * The L2 (or more generally Lp) objective is sum_i W(V_i)^p, where W(V_i) is the weight of all cut
 * hyperedges that contain a pin of V_i. The gain of a move therefore depends on the global values
 * W(V_i) at the time of the move and can not be attributed to single hyperedges. However, a move
 * (u, V_i, V_j) only changes W(V_i) and W(V_j), and the change of both values is the sum of
 * per-hyperedge contributions:
 *  - W(V_i) increases by w(e) if e becomes a cut edge  (cut penalty) and
 *           decreases by w(e) if V_i leaves e's connectivity set (km1 benefit)
 *  - W(V_j) increases by w(e) if V_j joins e's connectivity set (km1 penalty) and
 *           decreases by w(e) if e is removed from the cut (cut benefit)
 * These per-hyperedge contributions can be computed in parallel with the same auxiliary data
 * as for the soed metric. The global rollback then computes the gains via a parallel prefix
 * scan over the block weight deltas of the move sequence.
*/
class L2Rollback {

  using CutRecalculationData = typename CutRollback::RecalculationData;
  using Km1RecalculationData = typename Km1Rollback::RecalculationData;

 public:
  static constexpr bool supports_parallel_rollback = true;
  static constexpr bool needs_sequential_rollback = true;
  // ! The rollback computes the changes of the cut edge weight of the from and to block
  // ! of each move instead of its gain (see fromDelta(...) and toDelta(...))
  static constexpr bool computes_block_weight_deltas = true;

  struct RecalculationData {
    CutRecalculationData cut_data;
    Km1RecalculationData km1_data;

    RecalculationData() :
      cut_data(),
      km1_data() { }

    void reset() {
      cut_data.reset();
      km1_data.reset();
    }
  };

  // Updates the auxilliary data for a node move m with index m_id.
  static void updateMove(const MoveID m_id,
                         const Move& m,
                         vec<RecalculationData>& r) {
    r[m.to].km1_data.first_in = std::min(r[m.to].km1_data.first_in, m_id);
    r[m.from].km1_data.last_out = std::max(r[m.from].km1_data.last_out, m_id);
    r[m.from].cut_data.first_out = std::min(r[m.from].cut_data.first_out, m_id);
    r[m.to].cut_data.last_in = std::max(r[m.to].cut_data.last_in, m_id);
    ++r[m.from].cut_data.moved_out;
  }

  // Updates the number of non-moved in a block.
  static void updateNonMovedPinInBlock(const PartitionID block,
                                       vec<RecalculationData>& r) {
    r[block].km1_data.remaining_pins++;
  }

  // ! Change of the cut edge weight of block m.from caused by move m on hyperedge e
  template<typename PartitionedHypergraph>
  static HyperedgeWeight fromDelta(const PartitionedHypergraph& phg,
                                   const HyperedgeID e,
                                   const MoveID m_id,
                                   const Move& m,
                                   vec<RecalculationData>& r) {
    const HyperedgeWeight edge_weight = phg.edgeWeight(e);
    const HypernodeID edge_size = phg.edgeSize(e);
    // m is the last node that leaves m.from => m.from leaves the connectivity set of e
    const bool leaves_connectivity_set = r[m.from].km1_data.last_out == m_id &&
      r[m.from].km1_data.first_in > m_id && r[m.from].km1_data.remaining_pins == 0;
    // m is the first node that leaves m.from while all pins were in m.from => e becomes a cut edge
    const bool was_potentially_non_cut_edge_at_some_point =
      phg.pinCountInPart(e, m.from) + r[m.from].cut_data.moved_out == edge_size;
    const bool becomes_cut = was_potentially_non_cut_edge_at_some_point &&
      r[m.from].cut_data.first_out == m_id && m_id > r[m.from].cut_data.last_in;
    return (static_cast<HyperedgeWeight>(becomes_cut) -
            static_cast<HyperedgeWeight>(leaves_connectivity_set)) * edge_weight;
  }

  // ! Change of the cut edge weight of block m.to caused by move m on hyperedge e
  template<typename PartitionedHypergraph>
  static HyperedgeWeight toDelta(const PartitionedHypergraph& phg,
                                 const HyperedgeID e,
                                 const MoveID m_id,
                                 const Move& m,
                                 vec<RecalculationData>& r) {
    const HyperedgeWeight edge_weight = phg.edgeWeight(e);
    const HypernodeID edge_size = phg.edgeSize(e);
    // m is the first node that joins m.to => m.to joins the connectivity set of e
    const bool joins_connectivity_set = r[m.to].km1_data.first_in == m_id &&
      r[m.to].km1_data.last_out < m_id && r[m.to].km1_data.remaining_pins == 0;
    // m is the last node that joins m.to and afterwards all pins are in m.to => e is removed from the cut
    const bool was_potentially_non_cut_edge_at_some_point =
      phg.pinCountInPart(e, m.to) + r[m.to].cut_data.moved_out == edge_size;
    const bool becomes_non_cut = was_potentially_non_cut_edge_at_some_point &&
      r[m.to].cut_data.last_in == m_id && m_id < r[m.to].cut_data.first_out;
    return (static_cast<HyperedgeWeight>(joins_connectivity_set) -
            static_cast<HyperedgeWeight>(becomes_non_cut)) * edge_weight;
  }
};

}  // namespace mt_kahypar
