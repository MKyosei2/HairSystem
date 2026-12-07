# Contributing to HairSystem

HairSystem is a graduation-research implementation. Contributions should
preserve the traceability of experimental claims and the exact source and
artifact identity used to produce measurements.

## Workflow

1. Review the README, license scope, formal protocol and existing issues.
2. Propose substantive changes through a branch and pull request; direct
   main updates by the maintainer remain subject to review and tests.
3. Keep changes focused. Use C++17/Direct3D 11 and the existing PowerShell
   5.1/native tooling; do not reintroduce Python for the formal workflow.
4. Run the relevant source contracts, parser tests, Release x64 build,
   native/shader tests and packaging checks in an authorized environment.
5. Explain changed assumptions and attach sanitized evidence. Mark tests
   that were not executed. Do not fabricate a PASS or experimental result.

## Research integrity

The formal 70.32 protocol uses one Release x64 executable, 100,000 visible
strands, 4,000 guides, 24 followers per guide, 128 guide particles and 90
formal B0/P measurements (45 per method). Qualification is separate.
Changes to workload, timing, seed, scenario, hardware constraints, safety
gates or measurement definitions must be reviewed and explicitly documented.
Do not mix old or synthetic data with measurements of the current commit.

## Release authority and signing

The repository maintainer coordinates changes to signing workflow, release
producer, approved-artifact verifier, formal runner and evidence contracts.
CODEOWNERS identifies paths needing owner review, but is not an enforced
branch protection rule on its own. Only an actually accepted and authorized
SignPath project may submit a production signing request, using the
restricted signpath-release environment and approved policy. No credentials
may be submitted in a pull request. External contributors cannot approve
a signing request merely by changing a source file. The authorized release
owner reviews the candidate and independently confirms its manifest digest
and publisher. Actual Windows admission remains mandatory.

Contribute only material that you are authorized to license under the
[MIT software license and its scope](LICENSE-SCOPE.md). Identify third-party
code, assets, and applicable notices in the pull request. Do not upload
private research information, personal identifiers, raw unreviewed logs or
secrets. See [SECURITY.md](SECURITY.md) for private security reporting.
