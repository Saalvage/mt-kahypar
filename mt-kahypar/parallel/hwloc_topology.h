/*******************************************************************************
 * This file is part of KaHyPar.
 *
 * Copyright (C) 2019 Tobias Heuer <tobias.heuer@kit.edu>
 *
 * KaHyPar is free software: you can redistribute it and/or modify
 * it under the terms of the GNU General Public License as published by
 * the Free Software Foundation, either version 3 of the License, or
 * (at your option) any later version.
 *
 * KaHyPar is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with KaHyPar.  If not, see <http://www.gnu.org/licenses/>.
 *
 ******************************************************************************/
#pragma once

#include <vector>

#ifdef KAHYPAR_DISABLE_HWLOC
// ============================================================================
// Minimal hwloc-compatible stub.
//
// When Mt-KaHyPar is built with -DKAHYPAR_DISABLE_HWLOC=On (see CMakeLists.txt)
// the hwloc library is neither available nor linked. In that case the whole
// system is modelled as a single (synthetic) NUMA node that spans all logical
// CPUs, so the rest of the code (HardwareTopology, TBBInitializer, ...) keeps
// working unmodified. Only the subset of the hwloc API actually used by
// Mt-KaHyPar is implemented below.
// ============================================================================
#include <thread>

struct hwloc_bitmap_s {
  std::vector<bool> bits;
};
typedef hwloc_bitmap_s * hwloc_bitmap_t;
typedef hwloc_bitmap_t hwloc_cpuset_t;

typedef enum {
  HWLOC_OBJ_NUMANODE = 1,
  HWLOC_OBJ_CORE = 2,
  HWLOC_OBJ_PU = 3
} hwloc_obj_type_t;

struct hwloc_obj_s {
  hwloc_obj_type_t type;
  unsigned int os_index;
  hwloc_cpuset_t cpuset;
  hwloc_obj_s * parent;
  unsigned int arity;
  hwloc_obj_s ** children;
  hwloc_obj_s * next_cousin;
};
typedef hwloc_obj_s * hwloc_obj_t;

struct hwloc_topology_s {
  hwloc_obj_t node;
};
typedef hwloc_topology_s * hwloc_topology_t;

#define HWLOC_MEMBIND_INTERLEAVE 1
#define HWLOC_MEMBIND_MIGRATE    2

inline hwloc_cpuset_t hwloc_bitmap_alloc() {
  return new hwloc_bitmap_s();
}

inline void hwloc_bitmap_free(hwloc_cpuset_t bitmap) {
  delete bitmap;
}

inline hwloc_cpuset_t hwloc_bitmap_dup(hwloc_cpuset_t bitmap) {
  return new hwloc_bitmap_s(*bitmap);
}

inline void hwloc_bitmap_set(hwloc_cpuset_t bitmap, int id) {
  if ( id < 0 ) {
    return;
  }
  if ( static_cast<size_t>(id) >= bitmap->bits.size() ) {
    bitmap->bits.resize(static_cast<size_t>(id) + 1, false);
  }
  bitmap->bits[static_cast<size_t>(id)] = true;
}

inline int hwloc_stub_bitmap_first(hwloc_cpuset_t bitmap) {
  for ( size_t i = 0; i < bitmap->bits.size(); ++i ) {
    if ( bitmap->bits[i] ) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

inline int hwloc_stub_bitmap_next(hwloc_cpuset_t bitmap, int prev) {
  for ( size_t i = static_cast<size_t>(prev) + 1; i < bitmap->bits.size(); ++i ) {
    if ( bitmap->bits[i] ) {
      return static_cast<int>(i);
    }
  }
  return -1;
}

#define hwloc_bitmap_foreach_begin(id, bitmap)                                 \
  for ( id = hwloc_stub_bitmap_first(bitmap); id != -1;                        \
        id = hwloc_stub_bitmap_next(bitmap, id) )
#define hwloc_bitmap_foreach_end()

inline void stub_hwloc_topology_init(hwloc_topology_t* topology) {
  *topology = new hwloc_topology_s();
  (*topology)->node = nullptr;
}

inline void stub_hwloc_topology_load(hwloc_topology_t topology) {
  const unsigned int num_cpus =
    std::thread::hardware_concurrency() > 0 ? std::thread::hardware_concurrency() : 1;
  hwloc_obj_t node = new hwloc_obj_s();
  node->type = HWLOC_OBJ_NUMANODE;
  node->os_index = 0;
  node->parent = nullptr;
  node->next_cousin = nullptr;
  node->arity = num_cpus;
  node->children = new hwloc_obj_t[num_cpus];
  node->cpuset = hwloc_bitmap_alloc();
  for ( unsigned int i = 0; i < num_cpus; ++i ) {
    hwloc_obj_t core = new hwloc_obj_s();
    core->type = HWLOC_OBJ_CORE;
    core->os_index = i;
    core->parent = node;
    core->arity = 0;
    core->children = nullptr;
    core->cpuset = hwloc_bitmap_alloc();
    hwloc_bitmap_set(core->cpuset, static_cast<int>(i));
    node->children[i] = core;
    hwloc_bitmap_set(node->cpuset, static_cast<int>(i));
  }
  for ( unsigned int i = 0; i + 1 < num_cpus; ++i ) {
    node->children[i]->next_cousin = node->children[i + 1];
  }
  node->children[num_cpus - 1]->next_cousin = nullptr;
  topology->node = node;
}

inline void stub_hwloc_topology_destroy(hwloc_topology_t topology) {
  if ( topology == nullptr ) {
    return;
  }
  if ( topology->node != nullptr ) {
    for ( unsigned int i = 0; i < topology->node->arity; ++i ) {
      hwloc_obj_t core = topology->node->children[i];
      if ( core != nullptr ) {
        hwloc_bitmap_free(core->cpuset);
        delete core;
      }
    }
    delete[] topology->node->children;
    hwloc_bitmap_free(topology->node->cpuset);
    delete topology->node;
  }
  delete topology;
}

inline int hwloc_get_type_or_below_depth(hwloc_topology_t /* topology */, int /* type */) {
  // NUMA node is modelled at depth 0
  return 0;
}

inline hwloc_obj_t hwloc_get_obj_by_depth(hwloc_topology_t topology, int depth, int index) {
  if ( topology != nullptr && depth == 0 && index == 0 ) {
    return topology->node;
  }
  return nullptr;
}

inline int hwloc_set_membind(hwloc_topology_t /* topology */,
                             hwloc_cpuset_t /* cpuset */,
                             int /* policy */,
                             int /* flags */) {
  return 0;
}
#else
#include <hwloc.h>
#endif

namespace mt_kahypar {
namespace parallel {
/**
 * Static class responsible for initializing, destroying and
 * calling hwloc library. Calls to hwloc library are outsourced
 * to this class such that hardware topology can be mocked.
 */
class HwlocTopology {
 public:
  static void initialize(hwloc_topology_t& topology) {
#ifdef KAHYPAR_DISABLE_HWLOC
    stub_hwloc_topology_init(&topology);
    stub_hwloc_topology_load(topology);
#else
    hwloc_topology_init(&topology);
    hwloc_topology_load(topology);
#endif
  }

  static hwloc_obj_t get_first_numa_node(hwloc_topology_t topology) {
    int numa_depth = hwloc_get_type_or_below_depth(topology, HWLOC_OBJ_NUMANODE);
    hwloc_obj_t node = hwloc_get_obj_by_depth(topology, numa_depth, 0);

    // Special Case:
    // On some architecture the numa node is represented with a special node
    // (with a so called "special depth" < 0) without childs. The core nodes of the numa
    // node are then stored under another node (e.g. L3 Cache Node) on the same level
    // in the topology. Since, we rely on the assumption that we find all core nodes under
    // a numa node, we have to fix this here.
    if ( numa_depth < 0 ) {
      ASSERT(node->parent);
      for ( size_t i = 0; i < node->parent->arity; ++i ) {
        if ( node->parent->children[i]->type != HWLOC_OBJ_NUMANODE ) {
          node = node->parent->children[i];
          break;
        }
      }

      int current_index = 0;
      hwloc_obj_t current_node = node;
      while(current_node) {
        current_node->os_index = current_index++;
        current_node = current_node->next_cousin;
      }
    }

    return node;
  }

  static std::vector<int> get_cpus_of_numa_node_without_hyperthreads(hwloc_obj_t node) {
    std::vector<int> cpus;

    auto add_cpu_of_core = [&](hwloc_obj_t node) {
                             ASSERT(node->type == HWLOC_OBJ_CORE);
                             std::vector<int> core_cpus;
                             int cpu_id;
                             hwloc_bitmap_foreach_begin(cpu_id, node->cpuset) {
                               core_cpus.emplace_back(cpu_id);
                             }
                             hwloc_bitmap_foreach_end();
                             // Assume that core consists of two processing units (hyperthreads)
                             ASSERT(!core_cpus.empty());
                             cpus.push_back(core_cpus[0]);
                           };
    enumerate_all_core_units(node, add_cpu_of_core);

    return cpus;
  }

  static std::vector<int> get_cpus_of_numa_node_only_hyperthreads(hwloc_obj_t node) {
    std::vector<int> cpus;

    auto add_cpu_of_core = [&](hwloc_obj_t node) {
                             ASSERT(node->type == HWLOC_OBJ_CORE);
                             std::vector<int> core_cpus;
                             int cpu_id;
                             hwloc_bitmap_foreach_begin(cpu_id, node->cpuset) {
                               core_cpus.emplace_back(cpu_id);
                             }
                             hwloc_bitmap_foreach_end();
                             // Assume that core consists of two processing units (hyperthreads)
                             if ( core_cpus.size() >= 2 ) {
                              cpus.push_back(core_cpus[1]);
                             }
                           };
    enumerate_all_core_units(node, add_cpu_of_core);

    return cpus;
  }

  static void destroy_topology(hwloc_topology_t topology) {
#ifdef KAHYPAR_DISABLE_HWLOC
    stub_hwloc_topology_destroy(topology);
#else
    hwloc_topology_destroy(topology);
#endif
  }

 private:
  template <class F>
  static void enumerate_all_core_units(hwloc_obj_t node, F& func) {
    if (node->type == HWLOC_OBJ_CORE) {
      func(node);
      return;
    }

    for (size_t i = 0; i < node->arity; ++i) {
      enumerate_all_core_units(node->children[i], func);
    }
  }

  HwlocTopology() { }
};
}  // namespace parallel
}  // namespace mt_kahypar
