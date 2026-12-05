# Core evaluation quick template

Build HairSystemExperiment.vcxproj in Release x64. Create a JSON options file:

```json
{
  "cli": "bin/Release/hairgpu_cli/hairgpu_cli.exe",
  "input": "docs/sample_assets/proposal_edit_stack.csv",
  "teacher_dir": "out_suite/teacher",
  "bundle_dir": "out_suite/bundle",
  "output_dir": "out/core_eval",
  "max_active_clusters": 6,
  "max_active_guides": 64,
  "target_frame_ms": 16.67
}
```

Then run:

```powershell
.\bin\Release\HairSystemExperiment\HairSystemExperiment.exe --core-eval-config .\core_eval_options.json
```

Generated artifacts: core_eval_manifest.json, final_project_summary.json, final_project_report.md. Use a new output directory.
