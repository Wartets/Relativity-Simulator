# Project Structure

```text
Relativity-Simulator/
├── .github/
│   └── workflows/
│       ├── ci.yml
│       └── release.yml
│   
│
├── apps/
│   ├── cluster_worker/
│   │   └── main.cpp
│   │
│   ├── engine_cli/
│   │   └── main.cpp
│   │
│   ├── headless_exporter/
│   │   └── main.cpp
│   │
│   └── startup_preview/
│       └── main.cpp
│   
│
├── assets/
│   ├── fonts/
│   │   └── CommitMonoV143/
│   │       ├── CommitMono-400-Italic.otf
│   │       ├── CommitMono-400-Regular.otf
│   │       ├── CommitMono-700-Italic.otf
│   │       ├── CommitMono-700-Regular.otf
│   │       └── license.txt
│   │   
│   │
│   ├── media/
│   │   ├── 2_black_holes.png
│   │   ├── 3_black_holes.png
│   │   ├── bunch_of_planet.png
│   │   ├── inside_earth.png
│   │   ├── interface_preview.png
│   │   ├── kerr_rotation_accresion_disk_dense.png
│   │   ├── reissner_nordstrom_charged_real_skybox.png
│   │   ├── schwarzschild.png
│   │   ├── schwarzschild_darkmatter_earth.png
│   │   ├── schwarzschild_darkmatter_magjet.png
│   │   ├── schwarzschild_infall.gif
│   │   ├── schwarzschild_magjet.png
│   │   ├── schwarzschild_orbit_passby.gif
│   │   ├── schwarzschild_planet_top.png
│   │   ├── schwarzschild_preview.png
│   │   ├── schwarzschild_skybox_test.png
│   │   ├── silicate_asteroid.mp4
│   │   ├── star.png
│   │   └── star_planet.png
│   │
│   ├── site/
│   │   ├── css/
│   │   │   └── style.css
│   │   │
│   │   └── js/
│   │       ├── analysisView.js
│   │       ├── app.js
│   │       ├── dependenciesView.js
│   │       ├── docSearch.js
│   │       ├── docsLoader.js
│   │       ├── downloadsView.js
│   │       ├── graphRenderer.js
│   │       ├── icons.js
│   │       ├── markdown.js
│   │       ├── mediaView.js
│   │       └── syntaxHighlighter.js
│   │   
│   │
│   └── textures/
│       ├── sky/
│       │   ├── ambientcg/
│       │   │   ├── NightSkyHDRI001_1K/
│       │   │   │   └── NightSkyHDRI001_1K_TONEMAPPED.jpg
│       │   │   │
│       │   │   ├── NightSkyHDRI001_2K/
│       │   │   │   └── NightSkyHDRI001_2K_TONEMAPPED.jpg
│       │   │   │
│       │   │   ├── NightSkyHDRI001_4K/
│       │   │   │   └── NightSkyHDRI001_4K_TONEMAPPED.jpg
│       │   │   │
│       │   │   ├── NightSkyHDRI008_1K/
│       │   │   │   └── NightSkyHDRI008_1K_TONEMAPPED.jpg
│       │   │   │
│       │   │   ├── NightSkyHDRI008_2K/
│       │   │   │   └── NightSkyHDRI008_2K_TONEMAPPED.jpg
│       │   │   │
│       │   │   ├── NightSkyHDRI008_4K/
│       │   │   │   └── NightSkyHDRI008_4K_TONEMAPPED.jpg
│       │   │   │
│       │   │   └── LICENCE.txt
│       │   │
│       │   └── eso/
│       │       ├── eso0932a.tif
│       │       └── LICENCE.txt
│       │   
│       │
│       └── solarsystemscope/
│           ├── 1k_ceres_fictional.png
│           ├── 1k_earth_daymap.png
│           ├── 1k_earth_nightmap.png
│           ├── 1k_eris_fictional.png
│           ├── 1k_haumea_fictional.png
│           ├── 1k_jupiter.png
│           ├── 1k_makemake_fictional.png
│           ├── 1k_mars.png
│           ├── 1k_mercury.png
│           ├── 1k_neptune.png
│           ├── 1k_saturn.png
│           ├── 1k_sun.png
│           ├── 1k_uranus.png
│           ├── 1k_venus_atmosphere.png
│           ├── 1k_venus_surface.png
│           ├── 2k_ceres_fictional.png
│           ├── 2k_earth_daymap.png
│           ├── 2k_earth_nightmap.png
│           ├── 2k_eris_fictional.png
│           ├── 2k_haumea_fictional.png
│           ├── 2k_jupiter.png
│           ├── 2k_makemake_fictional.png
│           ├── 2k_mars.png
│           ├── 2k_mercury.png
│           ├── 2k_neptune.png
│           ├── 2k_saturn.png
│           ├── 2k_saturn_ring_alpha.png
│           ├── 2k_sun.png
│           ├── 2k_uranus.png
│           ├── 2k_venus_atmosphere.png
│           ├── 2k_venus_surface.png
│           └── LICENCE.txt
│       
│   
│
├── docs/
│   ├── testing/
│   │   ├── results/
│   │   │   ├── performance/
│   │   │   │   ├── engine_performance_report.csv
│   │   │   │   ├── engine_performance_report.json
│   │   │   │   └── engine_performance_report.md
│   │   │   │
│   │   │   ├── barnes_hut_octree.json
│   │   │   ├── barnes_hut_octree.md
│   │   │   ├── benchmark_simd_bundle.json
│   │   │   ├── benchmark_simd_bundle.md
│   │   │   ├── bssn_gauge_wave.json
│   │   │   ├── bssn_gauge_wave.md
│   │   │   ├── camera_navigation_modes.json
│   │   │   ├── camera_navigation_modes.md
│   │   │   ├── carter_constant.json
│   │   │   ├── carter_constant.md
│   │   │   ├── christoffel_solver.json
│   │   │   ├── christoffel_solver.md
│   │   │   ├── cie_spectral_pipeline.json
│   │   │   ├── cie_spectral_pipeline.md
│   │   │   ├── cluster_crypto_protocol.json
│   │   │   ├── cluster_crypto_protocol.md
│   │   │   ├── cluster_scheduler_stealing.json
│   │   │   ├── cluster_scheduler_stealing.md
│   │   │   ├── cluster_serialization_codecs.json
│   │   │   ├── cluster_serialization_codecs.md
│   │   │   ├── cluster_throughput.json
│   │   │   ├── cluster_throughput.md
│   │   │   ├── cluster_worker_execution.json
│   │   │   ├── cluster_worker_execution.md
│   │   │   ├── concurrent_command_injection.json
│   │   │   ├── concurrent_command_injection.md
│   │   │   ├── covariance_propagation.json
│   │   │   ├── covariance_propagation.md
│   │   │   ├── dark_matter_field.json
│   │   │   ├── dark_matter_field.md
│   │   │   ├── dark_matter_profiles.json
│   │   │   ├── dark_matter_profiles.md
│   │   │   ├── default_startup_scenario.json
│   │   │   ├── default_startup_scenario.md
│   │   │   ├── distributed_geodesic_pipeline.json
│   │   │   ├── distributed_geodesic_pipeline.md
│   │   │   ├── double_single.json
│   │   │   ├── double_single.md
│   │   │   ├── engine_performance.json
│   │   │   ├── engine_performance.md
│   │   │   ├── eos_tov.json
│   │   │   ├── eos_tov.md
│   │   │   ├── ephemeris_kepler.json
│   │   │   ├── ephemeris_kepler.md
│   │   │   ├── exotic_metrics.json
│   │   │   ├── exotic_metrics.md
│   │   │   ├── f_r_chameleon.json
│   │   │   ├── f_r_chameleon.md
│   │   │   ├── fishbone_moncrief_torus.json
│   │   │   ├── fishbone_moncrief_torus.md
│   │   │   ├── fits_exporter.json
│   │   │   ├── fits_exporter.md
│   │   │   ├── frame_transforms.json
│   │   │   ├── frame_transforms.md
│   │   │   ├── galaxy_collision_nbody.json
│   │   │   ├── galaxy_collision_nbody.md
│   │   │   ├── geodesic_bundle.json
│   │   │   ├── geodesic_bundle.md
│   │   │   ├── gravitational_waves.json
│   │   │   ├── gravitational_waves.md
│   │   │   ├── hdf5_serializer.json
│   │   │   ├── hdf5_serializer.md
│   │   │   ├── hermite4_aarseth.json
│   │   │   ├── hermite4_aarseth.md
│   │   │   ├── high_order_integrators.json
│   │   │   ├── high_order_integrators.md
│   │   │   ├── horizon_crossing.json
│   │   │   ├── horizon_crossing.md
│   │   │   ├── horizon_regime.json
│   │   │   ├── horizon_regime.md
│   │   │   ├── horizons_parser.json
│   │   │   ├── horizons_parser.md
│   │   │   ├── hulse_taylor_orbital_decay.json
│   │   │   ├── hulse_taylor_orbital_decay.md
│   │   │   ├── hyperbolic_motion.json
│   │   │   ├── hyperbolic_motion.md
│   │   │   ├── interval_arithmetic.json
│   │   │   ├── interval_arithmetic.md
│   │   │   ├── invariant_preservation.json
│   │   │   ├── invariant_preservation.md
│   │   │   ├── kerr_metrics.json
│   │   │   ├── kerr_metrics.md
│   │   │   ├── kerr_schild_geodesics.json
│   │   │   ├── kerr_schild_geodesics.md
│   │   │   ├── kerr_shadow_eht.json
│   │   │   ├── kerr_shadow_eht.md
│   │   │   ├── memory_arena.json
│   │   │   ├── memory_arena.md
│   │   │   ├── mercury_precession.json
│   │   │   ├── mercury_precession.md
│   │   │   ├── mond_rotation_curves.json
│   │   │   ├── mond_rotation_curves.md
│   │   │   ├── nodal_precession_leo.json
│   │   │   ├── nodal_precession_leo.md
│   │   │   ├── novikov_thorne_disk.json
│   │   │   ├── novikov_thorne_disk.md
│   │   │   ├── observer_tetrad.json
│   │   │   ├── observer_tetrad.md
│   │   │   ├── pcg64.json
│   │   │   ├── pcg64.md
│   │   │   ├── pn_conservative.json
│   │   │   ├── pn_conservative.md
│   │   │   ├── pn_radiation_reaction.json
│   │   │   ├── pn_radiation_reaction.md
│   │   │   ├── pn_spin_precession.json
│   │   │   ├── pn_spin_precession.md
│   │   │   ├── polarized_radiative_transfer.json
│   │   │   ├── polarized_radiative_transfer.md
│   │   │   ├── polynomial_chaos.json
│   │   │   ├── polynomial_chaos.md
│   │   │   ├── projection_modes.json
│   │   │   ├── projection_modes.md
│   │   │   ├── relativistic_hydro.json
│   │   │   ├── relativistic_hydro.md
│   │   │   ├── repl_parser.json
│   │   │   ├── repl_parser.md
│   │   │   ├── replay_loop.json
│   │   │   ├── replay_loop.md
│   │   │   ├── rocket_dynamics.json
│   │   │   ├── rocket_dynamics.md
│   │   │   ├── scenario_serializer.json
│   │   │   ├── scenario_serializer.md
│   │   │   ├── scheduler.json
│   │   │   ├── scheduler.md
│   │   │   ├── schwarzschild_shadow_render.json
│   │   │   ├── schwarzschild_shadow_render.md
│   │   │   ├── shapiro_delay.json
│   │   │   ├── shapiro_delay.md
│   │   │   ├── simd_vec.json
│   │   │   ├── simd_vec.md
│   │   │   ├── solar_deflection.json
│   │   │   ├── solar_deflection.md
│   │   │   ├── spectral_shift_beaming.json
│   │   │   ├── spectral_shift_beaming.md
│   │   │   ├── spherical_harmonics.json
│   │   │   ├── spherical_harmonics.md
│   │   │   ├── spk_reader.json
│   │   │   ├── spk_reader.md
│   │   │   ├── spsc_queue.json
│   │   │   ├── spsc_queue.md
│   │   │   ├── static_metrics.json
│   │   │   ├── static_metrics.md
│   │   │   ├── symplectic_gauss_legendre.json
│   │   │   ├── symplectic_gauss_legendre.md
│   │   │   ├── tensor_algebra.json
│   │   │   ├── tensor_algebra.md
│   │   │   ├── terrell_penrose.json
│   │   │   ├── terrell_penrose.md
│   │   │   ├── teves_metric.json
│   │   │   ├── teves_metric.md
│   │   │   ├── thread_pool.json
│   │   │   ├── thread_pool.md
│   │   │   ├── tidal_rotational_gravity.json
│   │   │   ├── tidal_rotational_gravity.md
│   │   │   ├── ui_multi_window.json
│   │   │   ├── ui_multi_window.md
│   │   │   ├── uncertain_quantity.json
│   │   │   ├── uncertain_quantity.md
│   │   │   ├── uncertainty_metrology.json
│   │   │   ├── uncertainty_metrology.md
│   │   │   ├── uncertainty_pce.json
│   │   │   ├── uncertainty_pce.md
│   │   │   ├── vacuum_cosmo_metrics.json
│   │   │   ├── vacuum_cosmo_metrics.md
│   │   │   ├── vtk_exporter.json
│   │   │   ├── vtk_exporter.md
│   │   │   ├── vulkan_compute_pipeline.json
│   │   │   ├── vulkan_compute_pipeline.md
│   │   │   ├── zonotope_propagation.json
│   │   │   └── zonotope_propagation.md
│   │   │
│   │   ├── suites/
│   │   │   ├── barnes_hut_octree.md
│   │   │   ├── bssn_gauge_wave.md
│   │   │   ├── camera_navigation_modes.md
│   │   │   ├── camera_projections.md
│   │   │   ├── carter_constant.md
│   │   │   ├── christoffel_solver.md
│   │   │   ├── cie_spectral_pipeline.md
│   │   │   ├── cluster_crypto_protocol.md
│   │   │   ├── cluster_scheduler_stealing.md
│   │   │   ├── cluster_serialization_codecs.md
│   │   │   ├── cluster_throughput.md
│   │   │   ├── cluster_worker_execution.md
│   │   │   ├── concurrent_command_injection.md
│   │   │   ├── covariance_propagation.md
│   │   │   ├── dark_matter_field.md
│   │   │   ├── dark_matter_profiles.md
│   │   │   ├── default_startup_scenario.md
│   │   │   ├── distributed_geodesic_pipeline.md
│   │   │   ├── double_single.md
│   │   │   ├── engine_performance.md
│   │   │   ├── eos_tov.md
│   │   │   ├── ephemeris_kepler.md
│   │   │   ├── exotic_metrics.md
│   │   │   ├── f_r_chameleon.md
│   │   │   ├── fishbone_moncrief_torus.md
│   │   │   ├── fits_exporter.md
│   │   │   ├── frame_transforms.md
│   │   │   ├── galaxy_collision_nbody.md
│   │   │   ├── geodesic_bundle.md
│   │   │   ├── gravitational_waves.md
│   │   │   ├── hdf5_serializer.md
│   │   │   ├── hermite4_aarseth.md
│   │   │   ├── high_order_integrators.md
│   │   │   ├── horizon_crossing.md
│   │   │   ├── horizon_regime.md
│   │   │   ├── horizons_parser.md
│   │   │   ├── hulse_taylor_orbital_decay.md
│   │   │   ├── hyperbolic_motion.md
│   │   │   ├── interval_arithmetic.md
│   │   │   ├── invariant_preservation.md
│   │   │   ├── kerr_metrics.md
│   │   │   ├── kerr_schild_geodesics.md
│   │   │   ├── kerr_shadow_eht.md
│   │   │   ├── memory_arena.md
│   │   │   ├── mercury_precession.md
│   │   │   ├── mond_rotation_curves.md
│   │   │   ├── nodal_precession_leo.md
│   │   │   ├── novikov_thorne_disk.md
│   │   │   ├── observer_tetrad.md
│   │   │   ├── pcg64.md
│   │   │   ├── pipeline_parity.md
│   │   │   ├── pn_conservative.md
│   │   │   ├── pn_radiation_reaction.md
│   │   │   ├── pn_spin_precession.md
│   │   │   ├── polarized_radiative_transfer.md
│   │   │   ├── polynomial_chaos.md
│   │   │   ├── projection_modes.md
│   │   │   ├── relativistic_hydro.md
│   │   │   ├── repl_parser.md
│   │   │   ├── replay_loop.md
│   │   │   ├── rocket_dynamics.md
│   │   │   ├── scenario_serializer.md
│   │   │   ├── scheduler.md
│   │   │   ├── schwarzschild_shadow_render.md
│   │   │   ├── shapiro_delay.md
│   │   │   ├── simd_bundle.md
│   │   │   ├── simd_vec.md
│   │   │   ├── solar_deflection.md
│   │   │   ├── spectral_shift_beaming.md
│   │   │   ├── spherical_harmonics.md
│   │   │   ├── spk_reader.md
│   │   │   ├── spsc_queue.md
│   │   │   ├── static_metrics.md
│   │   │   ├── symplectic_gauss_legendre.md
│   │   │   ├── tensor_algebra.md
│   │   │   ├── terrell_penrose.md
│   │   │   ├── teves_metric.md
│   │   │   ├── thread_pool.md
│   │   │   ├── tidal_rotational_gravity.md
│   │   │   ├── ui_multi_window.md
│   │   │   ├── uncertain_quantity.md
│   │   │   ├── uncertainty_metrology.md
│   │   │   ├── uncertainty_pce.md
│   │   │   ├── vacuum_cosmo_metrics.md
│   │   │   ├── vtk_exporter.md
│   │   │   ├── vulkan_compute_pipeline.md
│   │   │   └── zonotope_propagation.md
│   │   │
│   │   ├── CONTRIBUTING_TESTS.md
│   │   └── README.md
│   │
│   ├── ARCHITECTURE.md
│   ├── CLI_REFERENCE.md
│   ├── dependencies.json
│   ├── DESCRIPTION.md
│   ├── FILE_FORMATS.md
│   ├── INDEX.md
│   ├── MATHEMATICAL_FORMULATION.md
│   ├── TECHNICAL_MANUAL.md
│   └── TREE.md
│
├── include/
│   └── relativistic/
│       ├── capture/
│       │   ├── camera_path.hpp
│       │   ├── capture_coordinator.hpp
│       │   ├── capture_post_process.hpp
│       │   ├── capture_progress.hpp
│       │   ├── easing.hpp
│       │   ├── expression.hpp
│       │   ├── motion_script.hpp
│       │   ├── motion_script_file.hpp
│       │   ├── path_preview.hpp
│       │   ├── path_preview_builder.hpp
│       │   ├── physics_recorder.hpp
│       │   └── script_events.hpp
│       │
│       ├── core/
│       │   ├── diagnostics/
│       │   │   ├── crash_reporter.hpp
│       │   │   ├── diagnostics_paths.hpp
│       │   │   ├── diagnostics_registry.hpp
│       │   │   ├── diagnostics_session.hpp
│       │   │   ├── hang_watchdog.hpp
│       │   │   └── system_report.hpp
│       │   │
│       │   ├── math/
│       │   │   ├── christoffel.hpp
│       │   │   ├── four_vector_bundle.hpp
│       │   │   ├── geodesic_bundle.hpp
│       │   │   ├── riemann.hpp
│       │   │   ├── tensor.hpp
│       │   │   └── tensor_ops.hpp
│       │   │
│       │   ├── constants.hpp
│       │   ├── deterministic_replay.hpp
│       │   ├── engine_log.hpp
│       │   ├── engine_signature.hpp
│       │   ├── kerr_schild_null_integrator.hpp
│       │   ├── memory_arena.hpp
│       │   ├── pcg64.hpp
│       │   ├── physical_constants_engine.hpp
│       │   ├── schwarzschild_null_integrator.hpp
│       │   ├── sha256.hpp
│       │   ├── simd.hpp
│       │   ├── simd_math.hpp
│       │   ├── spherical_planar_null_integrator.hpp
│       │   ├── spsc_queue.hpp
│       │   ├── system_console.hpp
│       │   └── thread_pool.hpp
│       │
│       ├── cosmology/
│       │   ├── cosmology_settings.hpp
│       │   ├── dark_energy_models.hpp
│       │   └── lemaitre_tolman_bondi_profile.hpp
│       │
│       ├── dark_matter/
│       │   ├── barnes_hut.hpp
│       │   ├── dark_matter_field.hpp
│       │   ├── dark_matter_profiles.hpp
│       │   └── galaxy_model.hpp
│       │
│       ├── distributed/
│       │   ├── application_registration.hpp
│       │   ├── body_catalog.hpp
│       │   ├── cluster_config.hpp
│       │   ├── cluster_master_service.hpp
│       │   ├── cluster_node.hpp
│       │   ├── cluster_orchestrator.hpp
│       │   ├── cluster_telemetry.hpp
│       │   ├── compression_codecs.hpp
│       │   ├── compute_kernels.hpp
│       │   ├── compute_payloads.hpp
│       │   ├── crypto_channel.hpp
│       │   ├── discovery_service.hpp
│       │   ├── distribution_scheduler.hpp
│       │   ├── gpu_nbody_executor.hpp
│       │   ├── network_transport.hpp
│       │   ├── network_utils.hpp
│       │   ├── node_registry.hpp
│       │   ├── packet_protocol.hpp
│       │   ├── session_protocol.hpp
│       │   ├── slurm_interface.hpp
│       │   ├── task_payloads.hpp
│       │   ├── tile_renderer.hpp
│       │   ├── worker_instance_guard.hpp
│       │   ├── worker_options.hpp
│       │   ├── worker_service.hpp
│       │   └── worker_window.hpp
│       │
│       ├── dynamics/
│       │   ├── pn/
│       │   │   ├── pn_acceleration.hpp
│       │   │   ├── pn_body.hpp
│       │   │   ├── pn_gravitational_waves.hpp
│       │   │   ├── pn_integrator.hpp
│       │   │   ├── pn_nbody_system.hpp
│       │   │   ├── pn_orders.hpp
│       │   │   └── pn_spin_precession.hpp
│       │   │
│       │   ├── body_surface_layers.hpp
│       │   ├── bulk_body_actions.hpp
│       │   ├── complex_body_geometry.hpp
│       │   ├── complex_collision_solver.hpp
│       │   ├── complex_mesh_builders.hpp
│       │   ├── complex_shape_modifiers.hpp
│       │   ├── hulse_taylor_pulsar.hpp
│       │   ├── interaction_compatibility.hpp
│       │   ├── interaction_config.hpp
│       │   ├── interaction_solver.hpp
│       │   └── internal_structure.hpp
│       │
│       ├── gravimetry/
│       │   ├── legendre_table.hpp
│       │   ├── orbital_precession.hpp
│       │   ├── spherical_harmonics.hpp
│       │   └── tidal_perturbations.hpp
│       │
│       ├── hydro/
│       │   ├── solvers/
│       │   │   ├── con2prim.hpp
│       │   │   ├── constrained_transport.hpp
│       │   │   ├── grhd_solver.hpp
│       │   │   ├── reconstruction.hpp
│       │   │   ├── riemann_solvers.hpp
│       │   │   └── tov_solver.hpp
│       │   │
│       │   ├── eos.hpp
│       │   ├── fishbone_moncrief.hpp
│       │   ├── hydro_types.hpp
│       │   └── novikov_thorne.hpp
│       │
│       ├── integrators/
│       │   ├── cash_karp.hpp
│       │   ├── geodesic_state.hpp
│       │   ├── hermite4_aarseth.hpp
│       │   ├── horizon_manager.hpp
│       │   ├── rk45_adaptive.hpp
│       │   ├── step_controller.hpp
│       │   ├── symplectic_gauss_legendre.hpp
│       │   └── vernier9.hpp
│       │
│       ├── interferometry/
│       │   ├── fits_table.hpp
│       │   ├── oifits_writer.hpp
│       │   ├── visibility_synthesis.hpp
│       │   └── vlbi_array.hpp
│       │
│       ├── io/
│       │   ├── capture/
│       │   │   ├── capture_settings_io.hpp
│       │   │   ├── capture_studio_settings.hpp
│       │   │   ├── capture_target_settings.hpp
│       │   │   ├── recording_settings.hpp
│       │   │   ├── screenshot_capture_settings.hpp
│       │   │   ├── screenshot_exporter.hpp
│       │   │   └── video_capture_settings.hpp
│       │   │
│       │   ├── image/
│       │   │   ├── image_codecs.hpp
│       │   │   ├── image_format.hpp
│       │   │   └── image_stream_writers.hpp
│       │   │
│       │   ├── scenario/
│       │   │   ├── scenario_diff.hpp
│       │   │   ├── scenario_locator.hpp
│       │   │   └── scenario_serializer.hpp
│       │   │
│       │   ├── ephemeris_types.hpp
│       │   ├── fits_exporter.hpp
│       │   ├── frame_transforms.hpp
│       │   ├── hdf5_serializer.hpp
│       │   ├── horizons_parser.hpp
│       │   ├── spk_reader.hpp
│       │   ├── telemetry_table.hpp
│       │   ├── user_settings.hpp
│       │   └── vtk_exporter.hpp
│       │
│       ├── magnetosphere/
│       │   └── blandford_znajek.hpp
│       │
│       ├── metrics/
│       │   ├── bssn/
│       │   │   ├── bssn_constraints.hpp
│       │   │   ├── bssn_evolution.hpp
│       │   │   ├── bssn_grid.hpp
│       │   │   ├── bssn_interpolation.hpp
│       │   │   └── bssn_metric.hpp
│       │   │
│       │   ├── alcubierre.hpp
│       │   ├── bardeen_shadow.hpp
│       │   ├── eddington_finkelstein.hpp
│       │   ├── flat_minkowski.hpp
│       │   ├── flrw.hpp
│       │   ├── horizon_regime.hpp
│       │   ├── kerr.hpp
│       │   ├── kerr_de_sitter.hpp
│       │   ├── kerr_invariants.hpp
│       │   ├── kerr_newman.hpp
│       │   ├── kerr_schild.hpp
│       │   ├── lemaitre_tolman_bondi.hpp
│       │   ├── morris_thorne.hpp
│       │   ├── null_cone_quantum.hpp
│       │   ├── painleve_gullstrand.hpp
│       │   ├── reissner_nordstrom.hpp
│       │   ├── schwarzschild.hpp
│       │   ├── schwarzschild_de_sitter.hpp
│       │   ├── schwarzschild_isotropic.hpp
│       │   ├── spacetime_concept.hpp
│       │   ├── subsidiary_source_field.hpp
│       │   └── vaidya_evaporating.hpp
│       │
│       ├── modified_gravity/
│       │   ├── f_r_gravity.hpp
│       │   ├── mond.hpp
│       │   └── teves.hpp
│       │
│       ├── observer/
│       │   ├── camera_collision.hpp
│       │   ├── camera_projections.hpp
│       │   ├── coordinate_systems.hpp
│       │   ├── direction_projection.hpp
│       │   ├── observer_aberration.hpp
│       │   ├── observer_lapse.hpp
│       │   ├── observer_tetrad.hpp
│       │   ├── planet_orbit.hpp
│       │   ├── rocket_dynamics.hpp
│       │   ├── surface_geometry.hpp
│       │   ├── surface_walker.hpp
│       │   └── tetrad_transport.hpp
│       │
│       ├── optics/
│       │   ├── textures/
│       │   │   ├── earth_texture_catalog.hpp
│       │   │   ├── earth_texture_image.hpp
│       │   │   ├── sky_panorama_catalog.hpp
│       │   │   ├── sky_panorama_codecs.hpp
│       │   │   └── sky_panorama_image.hpp
│       │   │
│       │   ├── carter_ray_classifier.hpp
│       │   ├── cie_observer.hpp
│       │   ├── disk_thermal_profile.hpp
│       │   ├── generic_metric_tracer.hpp
│       │   ├── geodesic_ray_probe.hpp
│       │   ├── inverse_compton.hpp
│       │   ├── maxwell_juttner.hpp
│       │   ├── polarization_spectrum.hpp
│       │   ├── polarized_radiative_transfer.hpp
│       │   ├── radiative_processes.hpp
│       │   ├── spectral_shift.hpp
│       │   ├── spectrum.hpp
│       │   ├── stokes_vector.hpp
│       │   ├── terrell_penrose.hpp
│       │   └── tonemapping.hpp
│       │
│       ├── orchestrator/
│       │   ├── benchmark_metrics.hpp
│       │   ├── command.hpp
│       │   ├── performance_auto_tuner.hpp
│       │   ├── performance_profiler.hpp
│       │   ├── repl.hpp
│       │   ├── scene_diagnostics.hpp
│       │   ├── scheduler.hpp
│       │   ├── session_state.hpp
│       │   └── simulation_orchestrator.hpp
│       │
│       ├── render/
│       │   ├── accretion_disk/
│       │   │   ├── accretion_disk_model.hpp
│       │   │   ├── accretion_disk_settings.hpp
│       │   │   ├── hydro_disk_settings.hpp
│       │   │   └── hydro_disk_shading.hpp
│       │   │
│       │   ├── bodies/
│       │   │   ├── atmosphere_physics.hpp
│       │   │   ├── body_color_palette.hpp
│       │   │   ├── body_lighting.hpp
│       │   │   ├── body_orientation.hpp
│       │   │   ├── body_raytracer.hpp
│       │   │   ├── body_render_guard.hpp
│       │   │   ├── body_surface_shading.hpp
│       │   │   ├── complex_body_raytracer.hpp
│       │   │   ├── earth_surface_shading.hpp
│       │   │   ├── earth_terminator.hpp
│       │   │   └── earth_texture_requirements.hpp
│       │   │
│       │   ├── jet/
│       │   │   └── jet_settings.hpp
│       │   │
│       │   ├── skybox/
│       │   │   ├── skybox_cache.hpp
│       │   │   ├── skybox_renderer.hpp
│       │   │   └── skybox_settings.hpp
│       │   │
│       │   ├── tracers/
│       │   │   ├── exact_geodesic_tracer.hpp
│       │   │   ├── multi_source_tracer.hpp
│       │   │   ├── raytrace_common.hpp
│       │   │   └── spacetime_extended_tracer.hpp
│       │   │
│       │   ├── vulkan/
│       │   │   ├── shader_catalog_manager.hpp
│       │   │   ├── shader_precompiler_cli.hpp
│       │   │   ├── vulkan_compute_executor.hpp
│       │   │   ├── vulkan_context.hpp
│       │   │   ├── vulkan_device_report.hpp
│       │   │   └── vulkan_pipeline_cache.hpp
│       │   │
│       │   ├── camera_motion_controller.hpp
│       │   ├── color_tonemapping.hpp
│       │   ├── double_single.hpp
│       │   ├── embedded_shaders.hpp
│       │   ├── geodesic_compute_pipeline.hpp
│       │   ├── gpu_types.hpp
│       │   ├── opengl_async_pbo_uploader.hpp
│       │   ├── render_diagnostics.hpp
│       │   ├── software_compute_engine.hpp
│       │   └── viewport_display_config.hpp
│       │
│       ├── semiclassical/
│       │   └── hawking_unruh.hpp
│       │
│       ├── shaders/
│       │   └── geodesic_tracer_fp32.spv.hpp
│       │
│       ├── startup/
│       │   ├── application_info.hpp
│       │   ├── application_info.hpp.in
│       │   ├── application_registration.hpp
│       │   ├── application_resources.h
│       │   ├── machine_resource_coordinator.hpp
│       │   ├── platform_bootstrap.hpp
│       │   ├── single_instance_guard.hpp
│       │   ├── startup_preview_session.hpp
│       │   ├── startup_progress.hpp
│       │   ├── startup_sequence.hpp
│       │   ├── startup_window.hpp
│       │   └── window_icon.hpp
│       │
│       ├── ui/
│       │   ├── body_manager/
│       │   │   ├── body_catalog_list.hpp
│       │   │   ├── body_catalog_tab.hpp
│       │   │   ├── body_color_palette_editor.hpp
│       │   │   ├── body_creation_tab.hpp
│       │   │   ├── body_manager_context.hpp
│       │   │   ├── body_manager_types.hpp
│       │   │   ├── body_manager_window.hpp
│       │   │   ├── body_physics_extensions.hpp
│       │   │   ├── body_preset_library.hpp
│       │   │   ├── body_property_editor.hpp
│       │   │   ├── body_randomizer_config.hpp
│       │   │   ├── complex_catalog_tab.hpp
│       │   │   ├── complex_creation_tab.hpp
│       │   │   ├── complex_geometry_editor.hpp
│       │   │   ├── interactions_tab.hpp
│       │   │   ├── source_catalog_tab.hpp
│       │   │   ├── source_creation_tab.hpp
│       │   │   ├── source_property_editor.hpp
│       │   │   ├── system_dynamics_tab.hpp
│       │   │   └── system_presets.hpp
│       │   │
│       │   ├── hud/
│       │   │   ├── hud_element_registry.hpp
│       │   │   ├── hud_layout_config.hpp
│       │   │   ├── hud_linked_readouts.hpp
│       │   │   ├── hud_manager_window.hpp
│       │   │   ├── hud_preferences.hpp
│       │   │   └── hud_settings_panel.hpp
│       │   │
│       │   ├── input/
│       │   │   ├── gamepad_input.hpp
│       │   │   ├── input_actions.hpp
│       │   │   └── keybind_settings_window.hpp
│       │   │
│       │   ├── performance/
│       │   │   ├── performance_analysis_window.hpp
│       │   │   ├── performance_settings_window.hpp
│       │   │   └── performance_tuner_ui.hpp
│       │   │
│       │   ├── schematic/
│       │   │   ├── spatial_reference/
│       │   │   │   ├── spatial_reference_config.hpp
│       │   │   │   ├── spatial_reference_editor.hpp
│       │   │   │   └── spatial_reference_renderer.hpp
│       │   │   │
│       │   │   ├── schematic_panel.hpp
│       │   │   ├── schematic_primary_source_overlay.hpp
│       │   │   ├── schematic_view_config.hpp
│       │   │   └── schematic_view_renderer.hpp
│       │   │
│       │   ├── utils/
│       │   │   ├── compatibility_notes.hpp
│       │   │   ├── coordinate_aware_widgets.hpp
│       │   │   ├── coordinate_display.hpp
│       │   │   ├── interface_persistence.hpp
│       │   │   ├── multi_row_tab_bar.hpp
│       │   │   ├── numeric_slider_utils.hpp
│       │   │   ├── panel_text_helpers.hpp
│       │   │   ├── split_pane_layout.hpp
│       │   │   ├── tooltip_utils.hpp
│       │   │   └── window_chrome.hpp
│       │   │
│       │   ├── viewport/
│       │   │   ├── secondary_view_roles.hpp
│       │   │   ├── secondary_view_window.hpp
│       │   │   ├── secondary_viewport_manager.hpp
│       │   │   ├── viewport_display_editor.hpp
│       │   │   ├── viewport_display_resampler.hpp
│       │   │   └── viewport_primary_window.hpp
│       │   │
│       │   ├── accretion_disk_editor.hpp
│       │   ├── async_geodesic_probe.hpp
│       │   ├── auto_tuner_panel.hpp
│       │   ├── benchmark_workbench.hpp
│       │   ├── camera_control_config.hpp
│       │   ├── capture_studio_window.hpp
│       │   ├── capture_widgets.hpp
│       │   ├── cluster_panel.hpp
│       │   ├── constants_window.hpp
│       │   ├── control_panel_window.hpp
│       │   ├── cosmology_panel.hpp
│       │   ├── dark_matter_panel.hpp
│       │   ├── gpu_quality_evaluator.hpp
│       │   ├── horizon_zone_strip.hpp
│       │   ├── interactive_camera_controller.hpp
│       │   ├── interferometry_panel.hpp
│       │   ├── jet_magnetosphere_editor.hpp
│       │   ├── log_console_window.hpp
│       │   ├── metric_catalog.hpp
│       │   ├── motion_script_editor.hpp
│       │   ├── polarization_panel.hpp
│       │   ├── ray_probe_panel.hpp
│       │   ├── scenario_selector_window.hpp
│       │   ├── skybox_editor.hpp
│       │   ├── spacetime_source_panel.hpp
│       │   ├── spacetime_source_state.hpp
│       │   ├── spectrograph_window.hpp
│       │   ├── telemetry_window.hpp
│       │   ├── ui_manager.hpp
│       │   └── visual_diagnostics_window.hpp
│       │
│       ├── uncertainty/
│       │   ├── covariance.hpp
│       │   ├── interval.hpp
│       │   ├── metrology.hpp
│       │   ├── monte_carlo_bundle.hpp
│       │   ├── orbital_wrapping_benchmark.hpp
│       │   ├── pce_geodesic.hpp
│       │   ├── polynomial_chaos.hpp
│       │   ├── uncertain_quantity.hpp
│       │   ├── uncertainty_types.hpp
│       │   ├── variational_geodesic.hpp
│       │   └── zonotope.hpp
│       │
│       └── units/
│           ├── expression_engine.hpp
│           ├── unit_aware_widgets.hpp
│           └── unit_system.hpp
│       
│   
│
├── resources/
│   ├── app.manifest
│   ├── app.rc.in
│   ├── cluster_worker.icns
│   ├── cluster_worker.ico
│   ├── cluster_worker.manifest
│   ├── cluster_worker.png
│   ├── cluster_worker.rc.in
│   ├── headless_exporter.icns
│   ├── headless_exporter.ico
│   ├── headless_exporter.manifest
│   ├── headless_exporter.png
│   ├── headless_exporter.rc.in
│   ├── icon.icns
│   ├── icon.ico
│   ├── icon.png
│   ├── startup_preview.icns
│   ├── startup_preview.ico
│   ├── startup_preview.manifest
│   ├── startup_preview.png
│   └── startup_preview.rc.in
│
├── scenarios/
│   ├── alcubierre_warp_bubble.yaml
│   ├── annihilation_matter_antimatter.yaml
│   ├── binary_black_hole_inspiral.yaml
│   ├── collision_cascade_demo.yaml
│   ├── cometary_flyby_high_eccentricity.yaml
│   ├── electromagnetic_binary_charges.yaml
│   ├── extremal_kerr_near_horizon.yaml
│   ├── flrw_cosmological_expansion.yaml
│   ├── full_feature_test.yaml
│   ├── galaxy_collision.yaml
│   ├── grand_tour_multiplanet_system.yaml
│   ├── hulse_taylor_pulsar.yaml
│   ├── kerr_accretion_disk.yaml
│   ├── kerr_black_hole.yaml
│   ├── kerr_newman_charged_rotating.yaml
│   ├── morris_thorne_wormhole.yaml
│   ├── random_accretion_and_jets.yaml
│   ├── reissner_nordstrom_charged.yaml
│   ├── schwarzschild_accretion.yaml
│   ├── schwarzschild_dark_matter_jet.yaml
│   ├── schwarzschild_de_sitter_lambda.yaml
│   ├── solar_system_mercury.yaml
│   ├── thermodynamic_radiative_cooling.yaml
│   └── tidal_disruption_fragmentation.yaml
│
├── shaders/
│   ├── compiled/
│   │   └── current/
│   │   
│   │
│   ├── accretion_jet_radiative.glsl
│   ├── body_complex_geometry.glsl
│   ├── body_intersection_pipeline.glsl
│   ├── body_shading_common.glsl
│   ├── camera_projection.glsl
│   ├── color_spectral.glsl
│   ├── common_bindings.glsl
│   ├── dark_matter_lensing.glsl
│   ├── double_single_math.glsl
│   ├── geodesic_tracer_ds.comp
│   ├── geodesic_tracer_fp32.comp
│   ├── geodesic_tracer_fp64.comp
│   ├── geodesic_tracer_main.glsl
│   ├── monte_carlo_shadow.comp
│   ├── multi_source_tracer.glsl
│   ├── nbody_accel_fp64.comp
│   ├── procedural_noise.glsl
│   ├── skybox_procedural.glsl
│   ├── spacetime_extended_tracer.glsl
│   ├── spacetime_quantum_tracer.glsl
│   ├── spacetime_spherical_tracer.glsl
│   ├── spacetime_teves_metric.glsl
│   └── tile_prepass.comp
│
├── src/
│   ├── distributed/
│   │   ├── body_catalog.cpp
│   │   ├── cluster_master_service.cpp
│   │   ├── cluster_node.cpp
│   │   ├── cluster_orchestrator.cpp
│   │   ├── compression_codecs.cpp
│   │   ├── compute_kernels.cpp
│   │   ├── crypto_channel.cpp
│   │   ├── discovery_service.cpp
│   │   ├── distribution_scheduler.cpp
│   │   ├── gpu_nbody_executor.cpp
│   │   ├── network_transport.cpp
│   │   ├── network_utils.cpp
│   │   ├── packet_protocol.cpp
│   │   ├── slurm_interface.cpp
│   │   ├── task_payloads.cpp
│   │   ├── tile_renderer.cpp
│   │   ├── worker_options.cpp
│   │   ├── worker_service.cpp
│   │   └── worker_window.cpp
│   │
│   └── render/
│       ├── embedded_ds_shaders.cpp
│       └── embedded_shaders.cpp
│   
│
├── tests/
│   ├── support/
│   │   ├── engine_scenario.hpp
│   │   ├── gpu_test_utils.hpp
│   │   ├── metric_checks.hpp
│   │   └── test_harness.hpp
│   │
│   ├── benchmark_cluster_throughput.cpp
│   ├── benchmark_engine_performance.cpp
│   ├── benchmark_simd_bundle.cpp
│   ├── test_barnes_hut_octree.cpp
│   ├── test_bssn_gauge_wave.cpp
│   ├── test_camera_navigation_modes.cpp
│   ├── test_camera_projections.cpp
│   ├── test_carter_constant.cpp
│   ├── test_christoffel_solver.cpp
│   ├── test_cie_spectral_pipeline.cpp
│   ├── test_cluster_crypto_protocol.cpp
│   ├── test_cluster_scheduler_stealing.cpp
│   ├── test_cluster_serialization_codecs.cpp
│   ├── test_cluster_worker_execution.cpp
│   ├── test_concurrent_command_injection.cpp
│   ├── test_covariance_propagation.cpp
│   ├── test_dark_matter_field.cpp
│   ├── test_dark_matter_profiles.cpp
│   ├── test_default_startup_scenario.cpp
│   ├── test_distributed_geodesic_pipeline.cpp
│   ├── test_double_single.cpp
│   ├── test_eos_tov.cpp
│   ├── test_ephemeris_kepler.cpp
│   ├── test_exotic_metrics.cpp
│   ├── test_f_r_chameleon.cpp
│   ├── test_fishbone_moncrief_torus.cpp
│   ├── test_fits_exporter.cpp
│   ├── test_frame_transforms.cpp
│   ├── test_galaxy_collision_nbody.cpp
│   ├── test_geodesic_bundle.cpp
│   ├── test_gravitational_waves.cpp
│   ├── test_hdf5_serializer.cpp
│   ├── test_hermite4_aarseth.cpp
│   ├── test_high_order_integrators.cpp
│   ├── test_horizon_crossing.cpp
│   ├── test_horizon_regime.cpp
│   ├── test_horizons_parser.cpp
│   ├── test_hulse_taylor_orbital_decay.cpp
│   ├── test_hyperbolic_motion.cpp
│   ├── test_interval_arithmetic.cpp
│   ├── test_invariant_preservation.cpp
│   ├── test_kerr_metrics.cpp
│   ├── test_kerr_schild_geodesics.cpp
│   ├── test_kerr_shadow_eht.cpp
│   ├── test_memory_arena.cpp
│   ├── test_mercury_precession.cpp
│   ├── test_mond_rotation_curves.cpp
│   ├── test_nodal_precession_leo.cpp
│   ├── test_novikov_thorne_disk.cpp
│   ├── test_observer_tetrad.cpp
│   ├── test_pcg64.cpp
│   ├── test_pipeline_parity.cpp
│   ├── test_pn_conservative.cpp
│   ├── test_pn_radiation_reaction.cpp
│   ├── test_pn_spin_precession.cpp
│   ├── test_polarized_radiative_transfer.cpp
│   ├── test_polynomial_chaos.cpp
│   ├── test_projection_modes.cpp
│   ├── test_relativistic_hydro.cpp
│   ├── test_repl_parser.cpp
│   ├── test_replay_loop.cpp
│   ├── test_rocket_dynamics.cpp
│   ├── test_scenario_serializer.cpp
│   ├── test_scheduler.cpp
│   ├── test_schwarzschild_shadow_render.cpp
│   ├── test_shapiro_delay.cpp
│   ├── test_simd_vec.cpp
│   ├── test_solar_deflection.cpp
│   ├── test_spectral_shift_beaming.cpp
│   ├── test_spherical_harmonics.cpp
│   ├── test_spk_reader.cpp
│   ├── test_spsc_queue.cpp
│   ├── test_static_metrics.cpp
│   ├── test_symplectic_gauss_legendre.cpp
│   ├── test_tensor_algebra.cpp
│   ├── test_terrell_penrose.cpp
│   ├── test_teves_metric.cpp
│   ├── test_thread_pool.cpp
│   ├── test_tidal_rotational_gravity.cpp
│   ├── test_ui_multi_window.cpp
│   ├── test_uncertain_quantity.cpp
│   ├── test_uncertainty_metrology.cpp
│   ├── test_uncertainty_pce.cpp
│   ├── test_vacuum_cosmo_metrics.cpp
│   ├── test_vtk_exporter.cpp
│   ├── test_vulkan_compute_pipeline.cpp
│   └── test_zonotope_propagation.cpp
│
├── .gitattributes
├── .gitignore
├── 404.html
├── CMakeLists.txt
├── CODE_OF_CONDUCT.md
├── CONTRIBUTING.md
├── index.html
├── LICENSE
├── manifest.webmanifest
├── README.md
├── robots.txt
├── sitemap.xml
└── sw.js
```
