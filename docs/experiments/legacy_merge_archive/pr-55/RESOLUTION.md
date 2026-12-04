# SG-APT v2 candidate resolution

The candidate and Novelty01 final-evidence implementation independently changed the same GPU ABI and runtime. Preserve the current Main runtime as the active implementation; adopt the independently compatible safety/build changes below. All 37 candidate file versions remain exact historical blobs. The alternate generation-local payload protocol, strict capacity admission, continuous legacy-solver reference, and evaluation-revision protocol are not activated or claimed equivalent to the current implementation. They require a separate coherent runtime integration and GPU qualification, not a blind merge of interdependent code.

Active changes:
- `Directory.Build.targets`
- `apps/dx11_viewer/shaders/HairThesisLocalEditInvalidate.hlsl`
- `apps/dx11_viewer/src/GpuHairViewer_parts/02_resource_creation_and_shader_loading.inl`
- `apps/dx11_viewer/src/GpuHairViewer_parts/07_draw_path_and_gpu_timing.inl`
- `apps/dx11_viewer/src/GpuHairViewer_parts/11_experiment_env_and_performance_sample.inl`
- `apps/dx11_viewer/src/GpuHairViewer_parts/19_thesis_practical_edit_evaluation.inl`
- `tools/final_stage/hairgpu_novelty01_gate.py`
- `tools/final_stage/hairgpu_thesis_practical_report.py`
- `apps/dx11_viewer/src/GpuHairViewer.h`
- `apps/dx11_viewer/src/GpuHairViewer_parts/03_simulation_reset_and_frame_step.inl`
- `apps/dx11_viewer/src/GpuHairViewer.cpp`
- `tests/final_stage/test_novelty01_performance_readback_stability.py`
- `apps/dx11_viewer/src/GpuHairViewer_parts/17_novelty01_formal_evidence.inl`
- `tools/final_stage/hairgpu_novelty01_matrix.py`
- `HairSystem.vcxproj`
- `HairSystem.vcxproj.filters`
- `apps/dx11_viewer/CMakeLists.txt`

The original candidate commit remains in the merge ancestry. No experimental evidence or CI success is asserted by this resolution.
