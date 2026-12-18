# Contributing to energy-dashboard-for-kokkos

Thanks for your interest in improving `energy-dashboard-for-kokkos`. This guide covers the scope of
the project, how to set up a development environment and the conventions a pull
request is expected to follow. Everyone taking part is expected to follow the
[Code of Conduct](CODE_OF_CONDUCT.md).

## Scope and Settled Decisions

Please read this section before proposing a change to how energy is measured or
attributed.

- **GPUs only.** The connector reads NVIDIA, AMD and Intel GPUs. CPU and memory power are out of
  scope for now. The trace format already accepts other domains, but no connector samples them.
- **The analysis integrates power samples, whatever the GPU.** On NVIDIA, the samples are
  instant power: the NVML energy counter gave unreliable measurements in practice. On AMD
  and Intel, the connector derives them from the energy counter. The AMD power reading lags the
  load by more than a second, and older Level Zero versions have no power reading. The
  `energy_joules` column is parsed but ignored on purpose, please do not reintroduce it.
- **The connector lives here.** The KokkosP connector that writes the traces is in
  [`connector/`](connector). It builds against stubs of the vendor libraries in CI,
  so it needs no GPU to develop. The earlier 2025 version is carried by the upstream `kokkos-tools` pull
  requests linked in the README. Report connector bugs in this repository.

The attribution rules are described in the README under "Reading the Report" and the
input format in [DATA_SPEC.md](DATA_SPEC.md). A change to either must update both the
code and the document.

## Development Setup

Requirements: Rust 1.88 or newer. No GPU is needed to work on the analysis tool: the
traces in `examples/` were recorded on real GPUs.

```bash
git clone https://github.com/ethan-puyaubreau/energy-dashboard-for-kokkos.git
cd energy-dashboard-for-kokkos
cargo build
```

Run the same checks as CI before pushing:

```bash
cargo fmt --check
cargo clippy --all-targets -- -D warnings
cargo test
RUSTDOCFLAGS="-D warnings" cargo doc --no-deps
```

Try the tool on a recorded trace:

```bash
cargo run -- analyze examples/rtx3080ti_energy_bench --report report.html
```

## Code Map

| Module | Role |
| :--- | :--- |
| `src/model` | In-memory trace: events, power samples grouped per device, metadata |
| `src/parser` | Loading and validation of trace directories and rank subdirectories |
| `src/engine` | Power integration, energy attribution and the `run` command |
| `src/report` | Terminal table, Perfetto export and HTML report |
| `src/lib.rs` | Analysis and export pipeline shared by both commands |
| `connector/` | KokkosP connector (C++): one `sensor_*.cpp` per vendor library, with stubs and a smoke test for CI |
| `benchmark/` | Kokkos application used to produce real traces |
| `tests/` | Integration tests on the fixtures in `tests/fixtures`, and engine tests with values computed by hand |
| `examples/` | Traces recorded on real GPUs, used by the tutorial and the regression tests |

## Conventions

### Code

- Formatting is done by `cargo fmt` only, never by hand.
- Every public item has a `///` doc comment, enforced by `missing_docs` in CI.
- Comments and docs use plain ASCII.
- Non-trivial logic comes with a test. Unit tests live next to the code, end to end
  checks go in `tests/fixtures.rs`.
- A new fixture is a directory under `tests/fixtures` following
  [DATA_SPEC.md](DATA_SPEC.md). Keep synthetic fixtures small enough that expected
  values can be computed by hand.
- Traces recorded on real hardware go in `examples/` instead.
- CI runs the commands of `docs/tutorial.md` and checks the table rows and the `GPU` and
  `Note` lines it quotes. A change to the output updates the tutorial in the same commit,
  including the figures in its prose, which are checked by hand.

### Commits

Pull requests are merged with rebase, so every commit lands on `main` as is.

- One logical change per commit. Split refactoring, fixes and features.
- Every commit builds and passes the tests.
- Messages follow [Conventional Commits](https://www.conventionalcommits.org/) on a
  single line, with a scope when it helps, for instance
  `fix(engine): interpolate power at window boundaries`.
- No commit body unless the change really needs one.

### Changelog

Add a line under `## [Unreleased]` in [CHANGELOG.md](CHANGELOG.md) for any change a
user can notice, in the matching `Added`, `Changed`, `Removed` or `Fixed` subsection.
Internal refactoring does not need an entry.

## Pull Requests

1. Open an issue first for anything larger than a bug fix, so the approach can be
   agreed before you write the code.
2. Branch from `main`.
3. Run the local checks above.
4. Open the pull request and fill in the template.
5. CI must be green before merging.

## Reporting Bugs

Use the bug report template. An attribution bug can rarely be reproduced without the
trace, so attach the trace directory (`events.csv`, `power_samples.csv`,
`metadata.json`) as a zip archive when you can. `energy-dashboard-for-kokkos run --keep-trace <DIR>`
keeps it for you.

## Governance

The project has a single maintainer, Ethan Puyaubreau, who reviews and merges pull
requests and publishes releases. Decisions on scope and measurement are discussed in
issues and recorded in "Scope and Settled Decisions" above, so that a settled point
is not argued again in every pull request. The maintainer aims to give a first answer
to issues and pull requests within a week. A contributor with several merged pull
requests can ask to become a co-maintainer.

## Releasing

For maintainers only.

1. Bump `version` in `Cargo.toml`.
2. Rename `## [Unreleased]` in `CHANGELOG.md` to the new version and date, add a new
   empty `Unreleased` section and update the links at the bottom.
3. Merge to `main`, then tag and push:

   ```bash
   git tag -a vX.Y.Z -m "energy-dashboard-for-kokkos X.Y.Z"
   git push origin vX.Y.Z
   ```

The release workflow checks that the tag matches the crate version, builds the static
Linux binary and publishes the GitHub release with the changelog section as notes.
