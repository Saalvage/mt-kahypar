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

#include "mt-kahypar/partition/refinement/gains/block_cut_gain_cache_base.h"

#include <tbb/parallel_for.h>
#include <tbb/enumerable_thread_specific.h>
#include <tbb/concurrent_vector.h>

#include "mt-kahypar/datastructures/synchronized_edge_update.h"
#include "mt-kahypar/definitions.h"

namespace mt_kahypar {

template<typename PartitionedHypergraph>
MT_KAHYPAR_ATTRIBUTE_ALWAYS_INLINE
static void aggregateEdgeContributionForNode(const PartitionedHypergraph& partitioned_hg,
        const PartitionID block_of_u,
        const HyperedgeID he,
        HyperedgeWeight& incident_weight_aggregator,
        HyperedgeWeight& penalty_aggregator,
        vec<HyperedgeWeight>& benefit_aggregator) {
    const HypernodeID edge_size = partitioned_hg.edgeSize(he);
    if (edge_size <= 1) return;
    const HypernodeID pin_count = partitioned_hg.pinCountInPart(he, block_of_u);
    const HyperedgeWeight edge_weight = partitioned_hg.edgeWeight(he);
    incident_weight_aggregator += edge_weight;
    if (pin_count == edge_size) {
        penalty_aggregator += edge_weight;
    } else if (pin_count == 1) {
        penalty_aggregator -= edge_weight;
    }
    for (const PartitionID& to : partitioned_hg.connectivitySet(he)) {
        const HypernodeID to_pin_count = partitioned_hg.pinCountInPart(he, to);
        if (to_pin_count == edge_size - 1) {
            benefit_aggregator[to] -= edge_weight;
        }
        // if (pin_count != 0) // Always true
        benefit_aggregator[to] -= edge_weight;
    }
}

template<typename PartitionedHypergraph>
void BlockCutGainCacheBase::initializeGainCache(const PartitionedHypergraph& partitioned_hg) {
    ASSERT(!_is_initialized, "Gain cache is already initialized");
    ASSERT(_k <= 0 || _k >= partitioned_hg.k(),
    "Gain cache was already initialized for a different k" << V(_k) << V(partitioned_hg.k()));
    allocateGainTable(partitioned_hg.topLevelNumNodes(), partitioned_hg.k());

    if constexpr (requires { partitioned_hg.partSumCutEdgeWeights(); }) {
        _block_cuts = &partitioned_hg.partSumCutEdgeWeights();
    }

    tbb::enumerable_thread_specific<vec<Gain>> ets_mtb(_k, 0);
    tbb::concurrent_vector<HypernodeID> high_degree_vertices;
    tbb::parallel_for(tbb::blocked_range<HypernodeID>(HypernodeID(0), partitioned_hg.initialNumNodes()),
[&](tbb::blocked_range<HypernodeID>& r) {
        auto& acc = ets_mtb.local();
        for (HypernodeID u = r.begin(); u < r.end(); ++u) {
            if (!partitioned_hg.nodeIsEnabled(u)) continue;
            if (partitioned_hg.nodeDegree(u) > HIGH_DEGREE_THRESHOLD) {
                high_degree_vertices.push_back(u);
            } else {
                initializeGainCacheEntryForNode(partitioned_hg, u, acc);
            }
        }
    });

    // Compute gain of all high degree vertices
    for ( const HypernodeID& u : high_degree_vertices ) {
        tbb::enumerable_thread_specific<HyperedgeWeight> ets_mfp(0);
        tbb::enumerable_thread_specific<HyperedgeWeight> ets_mfiw(0);
        const PartitionID from = partitioned_hg.partID(u);
        const HypernodeID degree_of_u = partitioned_hg.nodeDegree(u);
        tbb::parallel_for(tbb::blocked_range<HypernodeID>(ID(0), degree_of_u),
          [&](tbb::blocked_range<HypernodeID>& r) {
          vec<HyperedgeWeight>& benefit_aggregator = ets_mtb.local();
          HyperedgeWeight& penalty_aggregator = ets_mfp.local();
          HyperedgeWeight& incident_weight_aggregator = ets_mfiw.local();
          size_t current_pos = r.begin();
          for ( const HyperedgeID& he : partitioned_hg.incidentEdges(u, r.begin()) ) {
            aggregateEdgeContributionForNode(partitioned_hg, from, he,
              incident_weight_aggregator, penalty_aggregator, benefit_aggregator);
            ++current_pos;
            if ( current_pos == r.end() ) {
              break;
            }
          }
        });

        // Aggregate thread locals to compute overall gain of the high degree vertex
        const HyperedgeWeight penalty_term = ets_mfp.combine(std::plus<HyperedgeWeight>());
        const HyperedgeWeight incident_weight = ets_mfiw.combine(std::plus<HyperedgeWeight>());
        _gain_cache[penalty_index(u)].store(penalty_term, std::memory_order_relaxed);
        for (PartitionID p = 0; p < _k; ++p) {
            HyperedgeWeight move_to_benefit = 0;
            for ( auto& l_move_to_benefit : ets_mtb ) {
                move_to_benefit += l_move_to_benefit[p];
                l_move_to_benefit[p] = 0;
            }
            _gain_cache[benefit_index(u, p)].store(move_to_benefit + incident_weight, std::memory_order_relaxed);
        }
    }
    _is_initialized = true;
}

bool BlockCutGainCacheBase::triggersDeltaGainUpdate(const SynchronizedEdgeUpdate& sync_update) {
    return sync_update.pin_count_in_from_part_after == 0 ||
        sync_update.pin_count_in_from_part_after == 1 ||
        sync_update.pin_count_in_to_part_after == 1 ||
        sync_update.pin_count_in_to_part_after == 2 ||
        sync_update.pin_count_in_from_part_after == sync_update.edge_size - 1 ||
        sync_update.pin_count_in_from_part_after == sync_update.edge_size - 2 ||
        sync_update.pin_count_in_to_part_after == sync_update.edge_size ||
        sync_update.pin_count_in_to_part_after == sync_update.edge_size - 1;
}


template<typename PartitionedHypergraph>
void BlockCutGainCacheBase::deltaGainUpdate(const PartitionedHypergraph& partitioned_hg,
                                   const SynchronizedEdgeUpdate& sync_update) {
    ASSERT(_is_initialized, "Gain cache is not initialized");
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
            ASSERT(nodeGainAssertions(u, from));
            if (partitioned_hg.partID(u) == from) {
                _gain_cache[penalty_index(u)].fetch_sub(edge_weight, std::memory_order_relaxed);
            }
        }
    } else if (pin_count_in_from_part_after == 0) {
        _gain_cache[penalty_index(sync_update.moved_node)].fetch_add(edge_weight, std::memory_order_relaxed);
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, from));
            _gain_cache[benefit_index(u, from)].fetch_add(edge_weight, std::memory_order_relaxed);
        }
    }

    if (pin_count_in_to_part_after == 1) {
        _gain_cache[penalty_index(sync_update.moved_node)].fetch_sub(edge_weight, std::memory_order_relaxed);
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, to));
            _gain_cache[benefit_index(u, to)].fetch_sub(edge_weight, std::memory_order_relaxed);
        }
    } else if (pin_count_in_to_part_after == 2) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, to));
            if (partitioned_hg.partID(u) == to && u != sync_update.moved_node) {
                _gain_cache[penalty_index(u)].fetch_add(edge_weight, std::memory_order_relaxed);
            }
        }
    }

    if (pin_count_in_from_part_after == edge_size - 1) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, from));
            _gain_cache[penalty_index(u)].fetch_sub(edge_weight, std::memory_order_relaxed);
            _gain_cache[benefit_index(u, from)].fetch_sub(edge_weight, std::memory_order_relaxed);
        }
    } else if (pin_count_in_from_part_after == edge_size - 2) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, from));
            _gain_cache[benefit_index(u, from)].fetch_add(edge_weight, std::memory_order_relaxed);
        }
    }

    if (pin_count_in_to_part_after == edge_size) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, to));
            _gain_cache[penalty_index(u)].fetch_add(edge_weight, std::memory_order_relaxed);
            _gain_cache[benefit_index(u, to)].fetch_add(edge_weight, std::memory_order_relaxed);
        }
    } else if (pin_count_in_to_part_after == edge_size - 1) {
        for (const HypernodeID& u : partitioned_hg.pins(he)) {
            ASSERT(nodeGainAssertions(u, to));
            _gain_cache[benefit_index(u, to)].fetch_sub(edge_weight, std::memory_order_relaxed);
        }
    }
}

template<typename PartitionedHypergraph>
void BlockCutGainCacheBase::uncontractUpdateAfterRestore(const PartitionedHypergraph& partitioned_hg,
                                                const HypernodeID u,
                                                const HypernodeID v,
                                                const HyperedgeID he,
                                                const HypernodeID pin_count_in_part_after) {
  (void)partitioned_hg;
  (void)u;
  (void)v;
  (void)he;
  (void)pin_count_in_part_after;
  throw 2;
}

template<typename PartitionedHypergraph>
void BlockCutGainCacheBase::uncontractUpdateAfterReplacement(const PartitionedHypergraph& partitioned_hg,
                                                    const HypernodeID u,
                                                    const HypernodeID v,
                                                    const HyperedgeID he) {
  (void)partitioned_hg;
  (void)u;
  (void)v;
  (void)he;
  throw 2;
}

template<typename PartitionedHypergraph>
void BlockCutGainCacheBase::initializeGainCacheEntryForNode(const PartitionedHypergraph& partitioned_hg,
                                                   const HypernodeID u,
                                                   vec<Gain>& benefit_aggregator) {
    const PartitionID block_of_u = partitioned_hg.partID(u);
    Gain penalty = 0;
    Gain incident_weight = 0;
    for (HyperedgeID e : partitioned_hg.incidentEdges(u)) {
        aggregateEdgeContributionForNode(partitioned_hg, block_of_u, e, incident_weight, penalty, benefit_aggregator);
    }

    _gain_cache[penalty_index(u)].store(penalty, std::memory_order_relaxed);
    for (PartitionID i = 0; i < _k; ++i) {
        _gain_cache[benefit_index(u, i)].store(benefit_aggregator[i] + incident_weight, std::memory_order_relaxed);
        benefit_aggregator[i] = 0;
    }
}


namespace {
#define BLOCK_CUT_INITIALIZE_GAIN_CACHE(X) void BlockCutGainCacheBase::initializeGainCache(const X&)
#define BLOCK_CUT_DELTA_GAIN_UPDATE(X) void BlockCutGainCacheBase::deltaGainUpdate(const X&,                     \
                                                                    const SynchronizedEdgeUpdate&)
#define BLOCK_CUT_RESTORE_UPDATE(X) void BlockCutGainCacheBase::uncontractUpdateAfterRestore(const X&,          \
                                                                              const HypernodeID, \
                                                                              const HypernodeID, \
                                                                              const HyperedgeID, \
                                                                              const HypernodeID)
#define BLOCK_CUT_REPLACEMENT_UPDATE(X) void BlockCutGainCacheBase::uncontractUpdateAfterReplacement(const X&,            \
                                                                                      const HypernodeID,   \
                                                                                      const HypernodeID,   \
                                                                                      const HyperedgeID)
#define BLOCK_CUT_INIT_GAIN_CACHE_ENTRY(X) void BlockCutGainCacheBase::initializeGainCacheEntryForNode(const X&,           \
                                                                                        const HypernodeID,  \
                                                                                        vec<Gain>&)
}

INSTANTIATE_FUNC_WITH_PARTITIONED_HG(BLOCK_CUT_INITIALIZE_GAIN_CACHE)
INSTANTIATE_FUNC_WITH_PARTITIONED_HG(BLOCK_CUT_DELTA_GAIN_UPDATE)
INSTANTIATE_FUNC_WITH_PARTITIONED_HG(BLOCK_CUT_RESTORE_UPDATE)
INSTANTIATE_FUNC_WITH_PARTITIONED_HG(BLOCK_CUT_REPLACEMENT_UPDATE)
INSTANTIATE_FUNC_WITH_PARTITIONED_HG(BLOCK_CUT_INIT_GAIN_CACHE_ENTRY)

}  // namespace mt_kahypar
