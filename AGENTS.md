# ArborX

ArborX is a header-only C++20 library for geometric search and related algorithms,
using Kokkos for performance portability and optional MPI for distributed work.

## Always do

- Carry authorized work through implementation and relevant verification. If
  blocked, state the concrete blocker and remaining work.
- Be concise and direct. Avoid flattery, filler, and ceremonial summaries.
- Read the relevant interface, implementation, callers, and tests before editing.
  State the intended behavior and verification plan. Explain algorithmic choices,
  correctness invariants, and significant tradeoffs.
- Inspect relevant commit history and documented rationale before changing a
  numerical convention, compatibility workaround, or algorithmic tradeoff.
- Trace failures to the first incorrect operation and fix it in the owning layer.
  Avoid downstream compensation that leaves the defect intact.
- State consequential assumptions and challenge incorrect premises with evidence.
- Choose the simplest coherent design for the affected code and callers. Consider
  how a new requirement would fit if it had been present from the start; examine
  types, data structures, and ownership before adding branches or copying logic.
  Reuse existing mechanisms or refactor affected code to consolidate duplicated
  domain logic. Keep redesign within the task's scope and avoid speculative
  abstractions, configuration, and extension hooks.
- Remove unused code created by your changes; report unrelated findings separately.
- Reuse suitable nearby patterns. Source is in `src/`, tests in `test/`, examples in
  `examples/`, benchmarks in `benchmarks/`, and API docs in
  `docs/source/API-Reference/`. Keep internal helpers in the existing detail layer.
- Honor minimum dependency versions in `CMakeLists.txt`; reuse compatibility
  helpers in `src/kokkos_ext/`.
- Propagate the supplied execution-space instance through kernels, allocations,
  and deep copies. Respect memory-space accessibility and device callability.
  Justify fences and host transfers by their visibility or lifetime requirements.
- Preserve existing supported combinations of dimensions, coordinate types, and
  index/offset types.
- Instrument new expensive algorithms and substantial phases (construction,
  search, communication) with Kokkos profiling regions. Prefer
  `Kokkos::Profiling::ScopedRegion` for lexical scopes; balance explicit
  `pushRegion`/`popRegion` calls on every exit path. Use stable `ArborX::` labels
  for regions, kernels, and allocations, following the code style guide. Avoid
  per-element regions and redundant nested regions. Do not add fences solely to
  mark region boundaries.
- Preserve communicator scope and collective participation, including empty
  ranks. Keep MPI-disabled builds working and respect
  `ARBORX_ENABLE_GPU_AWARE_MPI` before passing device buffers to MPI.

## Verification

Select checks for the changed behavior and file types.

- Extend existing Boost.Test tests and their device/type parametrization. For bug
  fixes, demonstrate failure before the fix and success afterward when practical.
  Use small behavioral tests with independently derived expectations or
  mathematical invariants; avoid reproducing the implementation in expected
  results. Cover relevant empty, singleton, duplicate, and boundary inputs.
- Characterization tests capture observed behavior; identify which behavior is an
  intended guarantee. Record reference-data provenance and independently justify
  changes to expected results.
- Test documented query contracts: compare unordered results without assuming
  traversal order, preserving multiplicity where relevant. Output callbacks must
  emit the same number of entries for a given (predicate, value) pair on every
  pass and must not depend on exactly-once side effects. Treat `early_exit` as a
  hint; see `docs/source/API-Reference/Callbacks.rst`. Justify numerical tolerances.
- Compile code that instantiates the changed headers. The interface library alone
  does not compile the implementation; compile-only and header self-containment
  checks are build targets, not runtime CTest cases.
- Start with the affected test target and CTest selection; for geometry, use
  `--target ArborX_Test_Geometry.exe` on the build command and
  `-R '^ArborX_Test_Geometry$'` on the CTest command. Broaden checks for shared
  changes. Include header self-containment checks for header changes, with
  `ARBORX_ENABLE_HEADER_SELF_CONTAINMENT_TESTS=ON`; for example, build
  `--target ArborX_HeaderSelfContained_geometry_ArborX_Point_hpp` for the point
  header. After adding headers, rerun CMake: header discovery uses a glob that
  does not automatically trigger reconfiguration.
- For distributed changes, configure with `-DARBORX_ENABLE_MPI=ON` and an explicit
  rank count, for example `-DMPIEXEC_MAX_NUMPROCS=2`. Run the affected tests with
  multiple ranks and exercise empty partitions. Use `ctest -V` to inspect the
  launcher and rank count; ranks are set at configuration time, while `ctest -j`
  controls concurrent tests. Run relevant available device backends and confirm
  tests actually executed.
- When changing shared headers or MPI conditionals, also compile an MPI-disabled
  configuration (`-DARBORX_ENABLE_MPI=OFF`).
- Measure performance changes on representative input sizes and distributions.
  Compare before and after with the same backend, compiler, inputs, and settings.
  Record the tested revisions, toolchain and dependency versions, configuration,
  exact commands, and measured results in benchmark documentation or the PR
  description. Identify inputs by dataset version or checksum, or by generator
  revision, parameters, and seed.
  State the hardware and report wins and regressions. Account for asynchronous
  execution in timings; explain changes in work, memory use, and communication.
  Repeat comparable runs and report the run count and spread; treat differences
  within measurement noise as inconclusive. Confirm the expected work completes
  in the timed region and produces correct results. Check end-to-end impact
  before generalizing a microbenchmark result.
- Follow `docs/source/Developer/CodeStyle.rst` and `.clang-format`. The pre-commit
  configuration pins clang-format 16. Run `pre-commit run --files <changed-files>`.
  Give new source files the existing license header; use include guards in headers.
- Update relevant examples and API docs when behavior changes. For Sphinx changes,
  use `docs/build_requirements.txt` and `make -C docs html` (warnings are errors).

Use an existing compatible build when available. For a new build, follow
`docs/source/Build.rst` and select the compiler/toolchain required by Kokkos.
The following is a baseline full-test example with Kokkos and Boost.Test
discoverable by CMake (otherwise supply `Kokkos_ROOT` and `Boost_ROOT`):

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_EXTENSIONS=OFF -DARBORX_ENABLE_TESTS=ON
cmake --build build --config Release --parallel 2
ctest --test-dir build -C Release --output-on-failure --no-tests=error
```

## Before finishing

- Record consequential choices, rejected alternatives, and consequences in
  relevant developer documentation or explanatory commit messages. Keep
  `AGENTS.md` focused on stable instructions and links.
- Update affected instructions when a change makes documented commands or
  constraints stale.
- Review the final diff for correctness, unintended changes, weak tests, temporary
  artifacts, and comments that repeat code rather than explain invariants.
- Report what changed, why, exact verification commands and results, and missing
  coverage, especially unavailable GPU hardware or MPI configurations. Base
  correctness, coverage, and performance claims on that evidence.
- Write commit messages from the final staged diff. Use Conventional Commits with
  a concise, imperative subject naming the concrete change, for example
  `fix(distributor): fence exports before MPI sends`. In the body, explain the
  problem, why the change solves it, and material tradeoffs; include relevant
  validation for fixes or performance claims. Omit session history and generic
  summaries such as "update code".

## Ask first

Ask when a consequential decision is unresolved and the task has not authorized it:

- The literal request conflicts with the stated goal, or materially different
  interpretations remain after inspecting the code.
- Change public API behavior, numerical guarantees, boundary or tie semantics.
- Add dependencies, raise minimum versions, or drop a supported backend.
- Accept a material tradeoff in accuracy, complexity, peak memory, or communication
  that the requested outcome does not resolve.

## Never do

- Hand-edit generated build outputs. Edit their templates or generators and
  regenerate them.
- Invent APIs, paths, library capabilities, or results. Verify uncertain facts or
  state the uncertainty.
- Overwrite unrelated user changes or include unrelated refactoring/reformatting.
- Hide failures by disabling tests, removing assertions, or loosening tolerances
  merely to make the implementation pass.
