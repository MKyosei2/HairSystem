# Runtime suite branch context (optional helper)

The current `Run_Final_Runtime_Suite.bat` remains authoritative. It includes immutable frozen asset handling and the newer 18-scenario complete run, so the historical launcher was not substituted. The branch-context helper can be used explicitly for a separate diagnostic directory; it must not override the fixed provenance requirements of the formal B0/P experiment.

From the repository root, use an existing suite configuration and a new diagnostic output directory:

```powershell
.\bin\Release\HairSystemExperiment\HairSystemExperiment.exe --branch-context . (Get-Command git.exe).Source docs/sample_assets/prenovelty_runtime_suite.json out/branch_context_diagnostic out/branch_context_diagnostic.env named
```

The original helper's usage and context schema are preserved in the archived PR #78 documentation. The helper refuses reuse of a directory associated with a different commit before materializing timelines. It does not run experiments or regenerate assets.

Build the Release x64 HairSystemExperiment project before use. Existing context files may be reused only when identical; conflicting output reuse is no longer supported even by an override. The diagnostic option allows detached HEAD but does not authorize formal evidence.
