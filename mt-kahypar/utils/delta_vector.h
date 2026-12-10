#pragma once

#include <list>
#include <memory>

#include "pooled_vector.h"
#include "mt-kahypar/datastructures/hypergraph_common.h"

namespace mt_kahypar {

struct delta_vector {
    template <typename T>
    delta_vector(const T* base) : _delta(base->size(), false) {
        for (std::size_t i = 0; i < base->size(); ++i) {
            if constexpr (requires{ (*base)[i].load(std::memory_order_relaxed); }) {
                _delta[i] = (*base)[i].load(std::memory_order_relaxed);
            } else {
                _delta[i] = (*base)[i];
            }
        }
    }

    template <typename PartitionedHypergraph>
    delta_vector(const PartitionedHypergraph& phg) : _delta(static_cast<std::size_t>(phg.k()), false) {
        for (std::size_t i = 0; i < _delta->size(); ++i) {
            _delta[i] = phg.partSumCutEdgeWeight(i);
        }
    }

    void add_at(std::size_t idx, HyperedgeWeight delta) {
        _delta[idx] += delta;
    }

    HyperedgeWeight max() {
        HyperedgeWeight max_delta = 0;
        for (HyperedgeWeight i : *_delta) {
            max_delta = std::max(max_delta, i);
        }
        return max_delta;
    }

private:
    PooledVector<HyperedgeWeight> _delta;
};

}
