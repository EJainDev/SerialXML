# Contributing

Thank you for your interest in contributing to SerialXML! All contributions are greatly appreciated. This document outlines the guidelines for contributing to the project.

## Table of Contents

- [Code of Conduct](#code-of-conduct)
- [Reporting Bugs](#reporting-bugs)
  - [Compile Errors](#compile-errors)
  - [Runtime Bugs](#runtime-bugs)
- [Feature Requests](#feature-requests)
- [Local Setup Instructions](#local-setup-instructions)
- [Testing Guidelines](#testing-guidelines)
- [Style & Commit Rules](#style--commit-rules)
- [Pull Request Guidelines](#pull-request-guidelines)
- [Review Process](#review-process)

## Code of Conduct

See [Code of Conduct](https://github.com/EJainDev/SerialXML/blob/main/CODE_OF_CONDUCT.md).

## Reporting Bugs

Before submitting a bug report, ensure the issue hasn't been reported already. Provide clear, concise details to help maintainers reproduce and fix the issue.

### Compile Errors

To report compile errors, specify:
1. The exact error message or symptom.
2. The compiler and version (for example, GCC 16.2.0 or Bloomberg Clang 21.0.0git) and the CMake version used (for example, 4.4.3).
3. The full compiler output / compilation log.
4. A minimal, self-contained reproducible example (smallest code that reproduces the problem).
5. The exact build commands or CMake preset used to reproduce the issue (for example: `cmake --preset debug-test-gcc` and `cmake --build --preset build-debug-test`).

### Runtime Bugs

To report runtime bugs, specify:
1. What happened.
2. What should have happened.
3. A minimal reproducing example.
4. Why it could have happened (optional).
5. Steps to reproduce the behavior (exact commands, inputs, and any environment information required to trigger the issue).

## Feature Requests

Feature requests drive the growth of this library. All requests are welcome, even if you cannot implement them yourself. The feature request template includes a "Testing Commitment" checkbox — please select one of the following options to indicate your level of involvement:

- **Test only**: I can help test or validate a PR but will not implement it.
- **Implement and test (PR)**: I will implement the feature and submit a PR that includes tests.
- **Neither**: I cannot implement or test this change; this is a request only.

When possible, prefer **Implement and test (PR)** so the change can be reviewed and merged more quickly. Include:
1. Feature description.
2. Intent and use case for the feature.
3. Example usage (optional).

## Local Setup Instructions

Open your checkout in VS Code and choose **Dev Containers: Reopen in Container**.
Select GCC 16.2 (GCC 16.2.0) or Bloomberg clang-p2996 (Clang 21.0.0git,
`f72d85e5`, libc++). Both use CMake 4.4.3 and Ninja. The project minimum is
CMake 4.3.3. Use the container compiler settings for C++26 reflection,
annotations and `import std`.

Run the following in either dev container from the repository root.
Each sets `CC` to keep the two builds separate.

```sh
out="build/test-$CC"
cmake -S . -B "$out" -G Ninja -DBUILD_TESTS=ON -DBUILD_BENCHMARKS=OFF
cmake --build "$out" -j2
ctest --test-dir "$out" --output-on-failure --no-tests=error
cmake -DSERIAL_XML_SOURCE_DIR="$PWD" -DSERIAL_XML_BINARY_DIR="$PWD/$out" -P tests/consumer/run.cmake
```

The repository presets select GCC explicitly. For a GCC debug build,
use `cmake --preset debug-test-gcc -DBUILD_BENCHMARKS=OFF` followed by
`cmake --build --preset build-debug-test -j2` and set `out=build/debug`
for the same test and consumer commands.

## Testing Guidelines

- With `BUILD_TESTS=ON`, CMake fetches the pinned AnnoTest 1.0.1 candidate
  and StructuralTuple v1.1.
  The first configure needs Git and network access. AnnoTest links against
  the SerialXML target from this checkout. Tests are off by default.
- Add a `[[= test{}]]` method to a suite in `tests/test_serial_xml.cpp`.
  Register new suites in `run_tests`. Use `assert_*` when later checks depend
  on success and `expect_*` to continue after a failure. Pass the expected
  value first to equality checks.
- List cases with `"$out/tests/serial_xml_tests" --list` or run one with
  `"$out/tests/serial_xml_tests" --filter Serialization.ReusesOutputAcrossDocuments`.
  Use `--xml-output results.xml` for a report.
- All tests must pass. Do not break existing functionality.
- Add new tests for new features.
- Add regression tests for bug fixes.
- Verify that changes compile and run correctly across supported platforms.

## Style & Commit Rules

- Format code using `clang-format`. Run `clang-format -i <file>` before committing.
- Follow general guidelines using `clang-tidy`. If you disable a check (globally or locally), explain the rationale in your PR.
- Use conventional commit messages: `<type>(<scope>): <description>`
  - `feat`: New feature
  - `fix`: Bug fix
  - `docs`: Documentation changes
  - `style`: Code style changes (formatting, semicolons, etc.)
  - `refactor`: Code refactoring
  - `test`: Adding or modifying tests
  - `chore`: Maintenance tasks

## Pull Request Guidelines

- Create a separate branch for each feature or fix.
- Keep PRs focused. One PR per feature/fix.
- Update documentation if API or behavior changes.
- Link related issues in the PR description.
- Ensure all tests pass locally before requesting a review.

## Review Process

1. **Local Verification:** Ensure all tests pass and code is formatted correctly.
2. **Maintainer Review:** Maintainers will evaluate functionality, code quality, and alignment with project goals.
3. **Feedback Loop:** Address review comments promptly. Push updates to the same branch.
4. **Merge:** Once approved, a maintainer will squash and merge the PR.
5. **Release:** Changes will be included in the next scheduled release or hotfix.

Thank you for helping improve SerialXML!
