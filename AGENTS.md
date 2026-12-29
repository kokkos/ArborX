# ArborX

ArborX is a header-only C++20 library for geometric search and related algorithms,
using Kokkos for performance portability and optional MPI for distributed work.

## Always do

- Complete authorized work and relevant verification. If blocked, state the blocker
  and remaining work.
- For exhaustive reviews, sweeps, or migrations, inventory and track every requested
  item. Report blocked or unchecked items; do not silently sample.
- Be concise and direct. Avoid flattery, filler, and ceremonial summaries.
- Before editing, read relevant interfaces, implementations, callers, and tests.
  State the intended behavior and verification plan. Explain algorithmic choices,
  invariants, and major tradeoffs. For shared interfaces or representations, trace
  affected template instantiations, memory layouts, and MPI/backend paths beyond
  direct callers.
- Read relevant commit history and rationale before changing numerical conventions,
  compatibility workarounds, or algorithmic tradeoffs. Distinguish documented
  reasons from inference; state when history gives no answer.
- Find and fix the first incorrect operation in its owning layer; do not mask it
  downstream. If repeated fixes fail the same check, reassess the hypothesis and
  test its assumptions before another patch.
- State consequential assumptions and challenge incorrect premises with evidence.
- Choose the simplest coherent design for affected code and callers. Consider how
  the requirement would fit if present from the start. Before adding branches or
  copying logic, examine types, data structures, and ownership. Compare viable
  representations for consequential structural choices. Prefer domain types and
  compile-time constraints that express invariants and reject invalid combinations.
  Make shared-state ownership and synchronization explicit. Reuse existing
  mechanisms or refactor affected code to consolidate duplicated domain logic.
  Keep redesign within task scope; avoid speculative abstractions, configuration,
  and extension hooks.
- Remove unused code created by your changes; report unrelated findings separately.
- Reuse suitable nearby patterns and the existing detail layer for internal helpers.
  Source: `src/`; tests: `test/`; examples: `examples/`; benchmarks: `benchmarks/`;
  API docs: `docs/source/API-Reference/`.
- Respect minimum dependency versions in `CMakeLists.txt`.
- Reuse existing Kokkos functionality and helpers in `src/kokkos_ext/`. Place
  general Kokkos extensions not yet available upstream in `src/kokkos_ext/`,
  keeping ArborX-specific logic in its existing layers. Suggest upstreaming
  extensions or fixes that could benefit other Kokkos projects, and explain the
  shared use case.
- Use the caller's execution-space instance for kernels, allocations, and deep
  copies. Respect memory-space accessibility and device callability. Justify fences
  and host transfers by visibility or lifetime requirements.
- Preserve supported combinations of dimensions, coordinate types, and index/offset
  types.
- Add Kokkos profiling regions around new expensive algorithms and substantial
  phases, such as construction, search, and communication. Prefer
  `Kokkos::Profiling::ScopedRegion` for lexical scopes; balance explicit
  `pushRegion`/`popRegion` calls on every exit path. Follow the code style guide for
  stable `ArborX::` region, kernel, and allocation labels. Avoid per-element or
  redundant nested regions. Do not add fences solely for region boundaries.
- Preserve communicator scope and collective participation, including empty ranks.
  Keep MPI-disabled builds working. Pass device buffers to MPI only as allowed by
  `ARBORX_ENABLE_GPU_AWARE_MPI`.

## Verification

Select checks for the changed behavior and file types.

- Extend existing Boost.Test tests and device/type parametrization. For bug fixes,
  demonstrate failure before and success after the fix when practical. Use small
  behavioral tests with independently derived expectations or mathematical
  invariants; avoid reproducing implementation logic in expected results. Cover
  relevant empty, singleton, duplicate, and boundary inputs.
- In characterization tests, identify which observed behaviors are intended guarantees.
  Record reference-data provenance and independently justify changed expectations.
  Before substantial refactors or migrations, establish a behavioral baseline or
  equivalence check. Verify each step before building on it.
- Test documented query contracts. Compare unordered results without assuming
  order, preserving multiplicity where relevant. Output callbacks must emit the
  same number of entries for each (predicate, value) pair on every pass and must
  not rely on exactly-once side effects. Treat `early_exit` as a hint; see
  `docs/source/API-Reference/Callbacks.rst`. Justify numerical tolerances.
- Compile code that instantiates changed headers; the interface target alone does
  not compile them. Compile-only and header self-containment checks are build
  targets, not runtime CTest cases.
- Start with affected build targets and CTest selections; broaden checks for shared
  changes. For geometry, build `--target ArborX_Test_Geometry.exe` and run CTest with
  `-R '^ArborX_Test_Geometry$'`. For header changes, enable
  `ARBORX_ENABLE_HEADER_SELF_CONTAINMENT_TESTS=ON` and build relevant self-containment
  targets, such as `--target ArborX_HeaderSelfContained_geometry_ArborX_Point_hpp`.
  Rerun CMake after adding headers: the discovery glob does not trigger reconfiguration.
- For distributed changes, configure `-DARBORX_ENABLE_MPI=ON` and an explicit rank
  count, such as `-DMPIEXEC_MAX_NUMPROCS=2`. Test multiple ranks and empty partitions.
  Use `ctest -V` to check the launcher and ranks; rank count is set at configuration,
  while `ctest -j` controls concurrent tests. Exercise relevant available device
  backends and confirm tests ran.
- When changing shared headers or MPI conditionals, also compile an MPI-disabled
  configuration (`-DARBORX_ENABLE_MPI=OFF`).
- Benchmark representative input sizes and distributions before and after, using
  the same backend, compiler, inputs, and settings. Record tested revisions, toolchain
  and dependency versions, configuration, exact commands, and measured results in
  benchmark docs or the PR description. Identify datasets by version or checksum,
  or record the generator revision, parameters, and seed. Repeat comparable runs;
  report their count and spread, and treat differences within noise as inconclusive.
  Ensure expected work completes within the timed region and produces correct
  results; account for asynchronous execution. Report hardware, wins, and
  regressions. Explain changes in work, memory use, and communication; support
  causal bottleneck claims with profiles or counters. Check end-to-end impact
  before generalizing microbenchmark results.
- Follow `docs/source/Developer/CodeStyle.rst` and `.clang-format`. The pre-commit
  configuration pins clang-format 16. Run `pre-commit run --files <changed-files>`.
  Give new source files the existing license header; use include guards in headers.
- Update affected examples and API docs when behavior changes. For Sphinx changes,
  use `docs/build_requirements.txt` and run `make -C docs html` (warnings are errors).

Reuse a compatible build when available. For new builds, follow
`docs/source/Build.rst` and select the compiler/toolchain Kokkos requires. With Kokkos
and Boost.Test discoverable by CMake (otherwise set `Kokkos_ROOT` and `Boost_ROOT`),
a baseline full-test build is:

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_EXTENSIONS=OFF -DARBORX_ENABLE_TESTS=ON
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

## Before finishing

- Record consequential decisions, rejected alternatives, and consequences in
  developer docs or commit messages. Keep `AGENTS.md` focused on stable instructions
  and links.
- Update instructions when changes make documented commands or constraints stale.
  For recurring mechanical mistakes within scope, prefer a type constraint, test,
  or automated check over more prose. Show it catches a real violation; keep
  guidance for judgment it cannot enforce.
- Review the final diff for correctness, unintended changes, weak tests, temporary
  artifacts, and comments that restate code instead of explaining invariants.
- Report changes, reasons, exact verification commands and results, and coverage
  gaps, especially unavailable GPU hardware or MPI configurations. Limit correctness,
  coverage, and performance claims to that evidence.
- Write Conventional Commits from the final staged diff. Use a concise imperative
  subject naming the concrete change, such as
  `fix(distributor): fence exports before MPI sends`. Explain the problem, why the
  change works, and material tradeoffs in the body; include relevant validation for
  fixes or performance claims. Omit session history and generic summaries such as
  "update code".

## Ask first

Ask when a consequential decision remains unresolved and the task has not authorized it:

- The literal request conflicts with the goal, or materially different
  interpretations remain after inspecting the code.
- Changing public API behavior, numerical guarantees, boundary or tie semantics.
- Adding dependencies, raising minimum versions, or dropping a supported backend.
- The requested outcome leaves a material tradeoff in accuracy, complexity, peak
  memory, or communication unresolved.

## Never do

- Hand-edit generated build outputs. Edit templates or generators and regenerate.
- Invent APIs, paths, library capabilities, or results. Verify uncertain facts or
  state the uncertainty.
- Overwrite unrelated user changes or include unrelated refactoring/reformatting.
- Hide failures by disabling tests, removing assertions, or loosening tolerances
  merely to pass.
