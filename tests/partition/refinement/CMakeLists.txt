target_sources(mtkahypar_tests PRIVATE
         bipartitioning_gain_policy_test.cc
         gain_policy_test.cc
         bipartitioning_gain_policy_test.cc
         gain_cache_test.cc
         )

if(KAHYPAR_ENABLE_QUALITY_FEATURES)
    target_sources(mtkahypar_tests PRIVATE
         problem_construction_test.cc
         flow_refinement_scheduler_test.cc
         flow_construction_test.cc
         )
endif()

if(KAHYPAR_ENABLE_DETERMINISTIC_FEATURES)
    target_sources(mtkahypar_tests PRIVATE deterministic_jet_refiner_test.cc deterministic_rebalancer_test.cc)
endif()

if(NOT KAHYPAR_DISABLE_HWLOC)
    # label_propagation_refiner_test currently depends on disabled legacy gain policies
endif()