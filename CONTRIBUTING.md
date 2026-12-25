# Contributing to srf-viz

Thank you for helping out! srf-viz is the srf viewers: the Qt desktop viewer, the terminal viewer (TUI) and the web viewer. It is part of the srf family of repositories
(a ROS 2–style C++20 robotics framework that needs no ROS) published by the
[dooboostore-robotics](https://github.com/dooboostore-robotics) organization.

The srf repositories are developed together in
[srf-examples](https://github.com/dooboostore-robotics/srf-examples), where each one is a git submodule under `libs/`.
You can work in this repository on its own, or inside that workspace:

```bash
git clone --recurse-submodules https://github.com/dooboostore-robotics/srf-examples.git
cd srf-examples/libs/srf-viz
```

Please read and follow our [Code of Conduct](CODE_OF_CONDUCT.md).

## Getting the code

This repository needs [srf-engine](https://github.com/dooboostore-robotics/srf-engine) (`srf_engine::srf_engine`)
and [srf-tf](https://github.com/dooboostore-robotics/srf-tf).
CMake looks for them next to this checkout (`../srf-engine`, `../srf-tf`) and downloads what is missing; pass
`-DSRF_ENGINE_DIR=/path/to/srf-engine` or `-DSRF_TF_DIR=` to use another location.

```bash
git clone https://github.com/dooboostore-robotics/srf-engine.git
git clone https://github.com/dooboostore-robotics/srf-viz.git
cd srf-viz
```

## Building and running the tests

Requirements: CMake ≥ 3.25, a C++20 compiler (GCC 12+ / Clang 15+), Ninja (optional), zlib and zstd (for srf-engine), git (the terminal viewer downloads FTXUI 6.1.9 with FetchContent unless exactly that version is installed). Qt 6.4+ Widgets for the Qt viewer (skipped when Qt is not found).

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build
ctest --test-dir build --output-on-failure
```

Each viewer can be switched off: `-DSRF_BUILD_VIZ=OFF` (Qt), `-DSRF_BUILD_VIZ_WEB=OFF` (web),
`-DSRF_BUILD_VIZ_TUI=OFF` (terminal). The tests are `srf_viz_core_tests`, `srf_viz_qt_tests`,
`srf_viz_web_tests` and `srf_viz_tui_tests` (each viewer's are built with it), and `tests/test_*.mjs` for the web viewer's
JavaScript, run with `node` when CMake finds it.
For changes to the web viewer (`artifacts/web/`), describe in the PR which browsers you checked.

The core, Qt and terminal tests use the small framework in `tests/support/check.hpp`: write a test with
`TEST(name) { ... }` and check with `CHECK(...)`. `tests/test_web.cpp` uses plain `assert`. Tests are
registered with CTest, so `ctest --test-dir build` runs them all.

## Coding style

- C++20. Builds must stay free of warnings with `-Wall -Wextra -Wpedantic`.
- Formatting follows [`.clang-format`](.clang-format) (Google-based, 2-space indent, 120 columns). Format only the
  lines you change — for example with `git clang-format` — and do not reformat whole files in a feature PR.
- [`.editorconfig`](.editorconfig) sets UTF-8, LF line endings and indentation for editors that support it.
- Write comments, documentation, commit messages and PR descriptions in English.
- Keep it simple: prefer the C++ standard library, and do not add a new dependency without discussing it in an
  issue first.

## Commits and pull requests

- Keep pull requests small and focused: one change per PR. Open an issue first for larger changes, so the design
  can be agreed before the code is written.
- Add or update tests for every logic change, and make sure the build and all tests pass locally.
- Update the documentation ([`docs/`](docs/)) and [`CHANGELOG.md`](CHANGELOG.md) (under `[Unreleased]`) in the
  same PR when behavior, options or public API change.
- Write commit subjects in the imperative mood, about 72 characters at most. A `type(scope):` prefix such as
  `feat(net):` or `fix(tf):` is common in this project's history.
- If a change also needs changes in other srf repositories, link the related PRs to each other.
- Fill in the pull request template: what changed, how you tested it, and the checklist.

## Reporting bugs and requesting features

Use [GitHub issues](https://github.com/dooboostore-robotics/srf-viz/issues/new/choose). For a bug, include the steps to
reproduce, what you expected and what happened, your OS, compiler and CMake versions, the commit you built, and the
relevant log output. Search the existing issues first.

Please do **not** report security vulnerabilities in public issues — see [SECURITY.md](SECURITY.md).

## Documentation

[`docs/`](docs/) — [architecture](docs/architecture.md), [Qt viewer plugins](docs/qt-plugins.md), [terminal viewer](docs/tui.md) and [web viewer](docs/web.md).

## License

By contributing, you agree that your contributions are licensed under the [MIT License](LICENSE) of this repository.
