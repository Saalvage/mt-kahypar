#pragma once

#include <vector>
#include <memory>

namespace mt_kahypar {

template <typename T>
struct PooledVector {
    PooledVector(std::size_t size, bool clean = true) {
        if (_pool.empty()) {
            vec = new std::vector<T>(size);
        } else {
            vec = _pool.back().release();
            _pool.pop_back();
            if (clean) {
                vec->assign(size, {});
            } else {
                vec->resize(size);
            }
        }
    }

    ~PooledVector() {
        if (vec != nullptr) {
            _pool.emplace_back(vec);
        }
    }

    PooledVector(const PooledVector&) = delete;
    PooledVector& operator=(const PooledVector&) = delete;

    PooledVector(PooledVector&& other) noexcept {
        vec = other.vec;
        other.vec = nullptr;
    }

    PooledVector& operator=(PooledVector&& other) noexcept {
        std::swap(vec, other.vec);
        return *this;
    }

    const std::vector<T>& operator*() const {
        return *vec;
    }

    std::vector<T>& operator*() {
        return *vec;
    }

    const std::vector<T>* operator->() const {
        return vec;
    }

    std::vector<T>* operator->() {
        return vec;
    }

    const T& operator[](std::size_t idx) const {
        return (*vec)[idx];
    }

    T& operator[](std::size_t idx) {
        return (*vec)[idx];
    }

private:
    std::vector<T>* vec;
    static thread_local inline std::vector<std::unique_ptr<std::vector<T>>> _pool;
};

}
