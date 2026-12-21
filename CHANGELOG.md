# Changelog

## 1.0.2

Existing applications continue to use `import serial_xml;` and the same CMake target.

- Split the module into core, serialization, and deserialization partitions.
- Share compile-time field metadata between readers and writers, removing the StructuralTuple dependency.
- Reduce initial serialization buffer allocations and reuse escape masks across calls.
- Index XML children for eligible mappings with eight or more child fields.
- Read ordered, unannotated aggregates directly in the value-returning `from_xml` overload.
- Read supported vectors directly inside those aggregates. Other layouts continue through the general reader.
