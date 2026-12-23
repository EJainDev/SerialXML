# SerialXML contributor instructions

## Release scope

`main` is the stable 1.x line: reflection-based C++26 serialization of typed objects to XML strings and deserialization from XML strings. Preserve `import serial_xml;`, `to_xml`, `from_xml`, existing annotations and error behavior, and the CMake target `serial_xml::serial_xml`. The v1.0.2 partitions and optimizations are internal. Do not bring experimental `work` branch modules (XSD, XSLT, XPath, etc.) into 1.x unless requested.

## Find the right code

- `include/serial_xml/serial_xml.cxx`: public module entry point. Keep consumers on the public import, not partitions.
- `include/serial_xml/core/`: shared field metadata, reflection, annotations, validation and errors. Keep field metadata shared rather than duplicating it in the reader and writer.
- `include/serial_xml/serialization/`: writer, escaping, attributes, containers and formatting.
- `include/serial_xml/deserialization/`: parser, nodes, conversions and reader. Keep the general reader fallback for shapes the ordered-aggregate fast path cannot handle. Reader changes should cover eligible and fallback cases.
- `tests/test_serial_xml.cpp`: Google Test behavior/regression cases. `tests/consumer/`: installed package, source consumption and README smoke checks. Update the CMake module file set when adding or moving a partition; update `docs/` and `examples/` if user-facing behavior changes.

## Build and verify

Use GCC 16.1+, CMake 4.3.3+, and Ninja; prefer the dev container if the host toolchain differs. Check `.tools/INDEX.md` if present before repeating build, test or benchmark work. It may contain local or branch-specific helpers; verify prerequisites before using them. Use CTK for noisy build/test output when installed (otherwise run the underlying commands). Keep raw logs in `build/`; inspect only relevant failure excerpts.

```sh
cmake --preset debug-test-gcc -DBUILD_BENCHMARKS=OFF
cmake --build --preset build-debug-test
ctest --test-dir build/debug --output-on-failure --no-tests=error
```

Start with a focused regression test (`ctest --test-dir build/debug -R 'Suite[.]Case' --output-on-failure --no-tests=error`), then run the full suite for code changes. CI uses `release-test-gcc` / `build-release-test`. For changes to modules, packaging, or public usage, also run the consumer check against the built tree:

```sh
cmake -DSERIAL_XML_SOURCE_DIR="$PWD" -DSERIAL_XML_BINARY_DIR="$PWD/build/debug" -P tests/consumer/run.cmake
```

For release/version changes, also verify `find_package(SerialXML <version> EXACT CONFIG REQUIRED)` against a clean install. For performance claims, compare release builds on the same workload and toolchain and report repeated-run medians; enable benchmarks only when needed.

Follow `.clang-format` and existing naming; keep PRs focused and report the checks actually run. See `CONTRIBUTING.md` for the contribution workflow.

## Token Efficiency

Batch related reads for each decision and keep file references. Revisit unchanged
evidence only for a new question. Extract just the needed fields from structured reports.

## Stable documentation

- Keep `docs/quickstart.md` as the runnable walkthrough. Include `examples/edit_settings.cpp` directly and keep the README preview and observed output in sync. Run the example from a fresh build directory in the dev container when changing the walkthrough.
- Verify public names against the module and examples. Pin the release in `docs/_snippets/CMakeLists.txt` and source installation instructions. Before a tag exists, test the consumer with the full candidate SHA and record what was actually tested.
- Use the existing Sphinx environment with `docs/requirements.txt`. Run `python -m sphinx -b html -n -W --keep-going docs build/docs/html` from the repository root. Check rendered navigation, local links and fragments, including the README links. Keep one toctree parent per page and retain existing URLs and anchors where practical.
