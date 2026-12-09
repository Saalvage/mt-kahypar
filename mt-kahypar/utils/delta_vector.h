#pragma once

#include <list>
#include <memory>

#include "mt-kahypar/datastructures/hypergraph_common.h"

namespace mt_kahypar {

struct delta_vector {
    template <typename T>
    delta_vector(const T* base) : delta_vector(base->size()) {
        for (std::size_t i = 0; i < base->size(); ++i) {
            if constexpr (requires{ (*base)[i].load(std::memory_order_relaxed); }) {
                (*_delta)[i] = (*base)[i].load(std::memory_order_relaxed);
            } else {
                (*_delta)[i] = (*base)[i];
            }
        }
    }

    template <typename PartitionedHypergraph>
    delta_vector(const PartitionedHypergraph& phg) : delta_vector(static_cast<std::size_t>(phg.k())) {
        for (std::size_t i = 0; i < _delta->size(); ++i) {
            (*_delta)[i] = phg.partSumCutEdgeWeight(i);
        }
    }

    delta_vector(const delta_vector&) = delete;
    delta_vector& operator=(const delta_vector&) = delete;

    ~delta_vector() {
        _pool.emplace_back(_delta);
    }

    void add_at(std::size_t idx, HyperedgeWeight delta) {
        (*_delta)[idx] += delta;
    }

    HyperedgeWeight max() {
        HyperedgeWeight max_delta = 0;
        for (HyperedgeWeight i : *_delta) {
            max_delta = std::max(max_delta, i);
        }
        return max_delta;
    }

private:
    delta_vector(std::size_t size) {
        if (_pool.empty()) {
            _delta = new std::vector<HyperedgeWeight>(size);
        } else {
            _delta = _pool.back().release();
            _pool.pop_back();
            _delta->clear();
            _delta->resize(size);
        }
    }

    std::vector<HyperedgeWeight>* _delta;
    static thread_local inline std::list<std::unique_ptr<std::vector<HyperedgeWeight>>> _pool;
};

}
