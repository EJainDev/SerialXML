# Changelog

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
