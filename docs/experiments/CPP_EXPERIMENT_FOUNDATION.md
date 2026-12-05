# Native experiment migration: foundation (development only)

This is an additive C++17 foundation for the migration branch. It is not an
implementation of the 70.32 formal run. Existing Python and PowerShell entry
points remain active and must not be deleted until their replacement is
connected and equivalence-tested.

## Build and test

From a VS 2022 Developer PowerShell:
```powershell
msbuild HairSystemExperiment.vcxproj /m /p:Configuration=Release /p:Platform=x64
.\bin\Release\HairSystemExperiment\HairSystemExperiment.exe --self-test
```

The independent MSBuild target uses Windows SDK BCrypt and Win32 APIs, no
Python, pip, third-party download, or runtime package manager. It uses a
static MSVC runtime. Windows application control and signature requirements
still apply; no security policy changes are performed. The existing Viewer
project and its signing path are unchanged.

## Foundation contract

- UTF-8 JSON parser/writer with duplicate-key rejection, nesting bound,
  strict escaping and surrogate handling; deterministic object ordering.
  Number lexemes are preserved: NOT Python canonical JSON hash equivalence.
- JSONL and quoted CSV parsing/writing, including BOM, multiline fields and
  trailing empty fields; no application schema validation yet.
- SHA-256 through CNG, streaming file reads, no-replace atomic file publish.
- Windows child process runner: explicit absolute executable/cwd, CRT
  argument quoting, restricted inherited standard handles, separate raw
  stdout/stderr files, job-object process tree and timeout, native exit code
  and immutable start/final JSON records. Inherits parent environment;
  per-case environment overrides and hardware telemetry are future work.
  Detached workers are not supported by this runner.
- Development-only session creation checks the branch, expected HEAD,
  tree SHA and clean worktree. Outputs are restricted to an external
  directory. No formal evidence is generated.
- Statistics: finite sample filtering, linear interpolation (n-1) for
  p95/p99 and strict over-budget comparison. Numeric edge cases and exact
  Python fmean/canonical JSON equivalence remain to be tested.

## Migration gate

Do not use this tool to run a formal experiment. Formal Prepare, formal asset
binding, Qualification execution, 90-run matrix, Window Guard, Report,
FinalGate, Archive, and local-debug recovery are not yet implemented. Exit 92 must remain
fatal, guard failure 96 must remain fatal, and performance/quality
threshold misses remain recorded scientific outcomes, not integrity
failures. The legacy files remain the reference and live execution path.
Delete Python sources only after callers, tests and CI are migrated.

## Native preparation increment

The development-only preparation command now performs host admission, a
Release Viewer rebuild, signing through the existing signing script using
an explicit certificate thumbprint, native/shader self-tests, canonical
100k asset export and validation, and an immutable development manifest.
It intentionally requires the migration branch and writes no formal
session or formal qualification result. It is not a substitute for the
existing formal runner. The qualification plan records the 30 fixed
diagnostic runs plus 2/4/6 thermal-conditioning runs; it does not run them.
The legacy Python files remain reachable from the old formal runner and CI.
