/*******************************************************************************
 * MIT License
 *
 * This file is part of Mt-KaHyPar.
 *
 * Copyright (C) 2019 Lars Gottesbüren <lars.gottesbueren@kit.edu>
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

#include <algorithm>
#include <cmath>
#include <concepts>
#include <limits>

#include "mt-kahypar/datastructures/hypergraph_common.h"

template <typename T>
struct ApproxEqual {
    T a, b;

    ApproxEqual(T a, T b) : a(a), b(b) {}

    operator bool() const {
        return a == b;
    }
};

template <std::floating_point T>
struct ApproxEqual<T> {
    T a, b;

    ApproxEqual(T a, T b) : a(a), b(b) {}

    operator bool() const {
        return std::abs(a - b) <= std::numeric_limits<T>::epsilon() * std::max(std::abs(a), std::abs(b));
    }
};

template <>
struct ApproxEqual<mt_kahypar::CombinedGains> {
    mt_kahypar::CombinedGains a, b;

    ApproxEqual(mt_kahypar::CombinedGains a, mt_kahypar::CombinedGains b) : a(a), b(b) {}

    operator bool() const {
        const float margin = 8.f * std::numeric_limits<float>::epsilon();
        auto component_is_equal = [margin](float x, float y) {
            const float scale = std::max({1.f, std::abs(x), std::abs(y)});
            return std::abs(x - y) <= margin * scale;
        };
        return component_is_equal(a.high, b.high) && component_is_equal(a.low, b.low);
    }
};
