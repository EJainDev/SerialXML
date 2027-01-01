# Changelog

## 1.0.5

- Add Bloomberg Clang P2996 with libc++ alongside GCC. The public module
  `serial_xml` and CMake target `serial_xml::serial_xml` are unchanged.
- Provide dev containers for GCC 16.2.0 and Bloomberg Clang 21.0.0git
  (`f72d85e5`), both with CMake 4.4.3 and Ninja.
- Use scalar XML escaping when `<simd>` is unavailable. The tested libc++
  also lacks `std::inplace_vector`. GCC retains both capabilities.
- Run the full AnnoTest suite and source and installed consumer checks on
  both compilers. Tests remain optional.

## 1.0.4

- Improve serialization and deserialization performance and correct the
  CMake package version to 1.0.4. See the [historical measurements](docs/benchmarks.md).

## 1.0.3

- Add the runnable `edit_settings` example. It reads an XML string into a typed
  object, changes the revision and verifies the XML written back.
- Rewrite the README and documentation around a shared quick start, CMake
  integration, XML mapping, error handling and the public API.

## 1.0.2

Existing applications continue to use `import serial_xml;` and the same CMake target.

- Split the module into core, serialization, and deserialization partitions.
- Share compile-time field metadata between readers and writers, removing the StructuralTuple dependency.
- Reduce initial serialization buffer allocations and reuse escape masks across calls.
- Index XML children for eligible mappings with eight or more child fields.
- Read ordered, unannotated aggregates directly in the value-returning `from_xml` overload.
- Read supported vectors directly inside those aggregates. Other layouts continue through the general reader.
