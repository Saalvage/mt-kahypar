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

#include "mt-kahypar/datastructures/hypergraph_common.h"
#include "mt-kahypar/datastructures/priority_queue.h"
#include "mt-kahypar/partition/refinement/gains/l2/l2_rollback.h"

namespace mt_kahypar {

class BottleneckRollback : public L2Rollback {
 public:
  template<typename PartitionedHypergraph>
  static void computeGains(const PartitionedHypergraph& phg,
                           const vec<std::pair<HyperedgeWeight, HyperedgeWeight>>& block_cut_deltas,
                           vec<Move>& moves) {
    ds::ExclusiveHandleHeap<ds::MaxHeap<HyperedgeWeight, PartitionID>> heap(phg.k());
    for (PartitionID i = 0; i < phg.k(); ++i) {
      heap.insert(i, phg.partSumCutEdgeWeight(i));
    }

    for (size_t i = block_cut_deltas.size(); i > 0; --i) {
      Move& m = moves[i - 1];
      if (m.isValid()) {  // skip locally reverted moves
        const auto& [from_delta, to_delta] = block_cut_deltas[i - 1];
        HyperedgeWeight old = heap.topKey();
        heap.adjustKey(m.from, heap.getKey(m.from) - from_delta);
        heap.adjustKey(m.to, heap.getKey(m.to) - to_delta);
        m.gain = heap.topKey() - old;
      }
    }
  }
};

}  // namespace mt_kahypar
