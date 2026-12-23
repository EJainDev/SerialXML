# SerialXML v1.0.3

![SerialXML — Modern C++ XML Serialization](assets/SerialXML.png)

SerialXML maps XML strings to typed C++26 objects and writes those objects back to XML strings. With `import serial_xml;`, reflection maps members by name and annotations customize the XML.

## Quick start

[Edit settings](examples/edit_settings.cpp) reads literal XML, checks that the values are `3` and `"Test & QA"`, then changes only the revision.

```text
Input:  <settings revision="3"><profile_name>Test &amp; QA</profile_name></settings>
Output: <settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>
```

Open the repository in a dev container. From the checkout root inside the container, run:

```sh
cmake -S . -B build/launch-103 -G Ninja -DBUILD_EXAMPLES=ON -DBUILD_TESTS=OFF -DBUILD_BENCHMARKS=OFF
cmake --build build/launch-103 --target edit_settings
./build/launch-103/examples/edit_settings
```

**Toolchain** — Use GCC 16.1+ with C++26 reflection, annotations and `import std`, CMake 4.3.3+ and Ninja. The dev container supplies GCC 16.2 and CMake 4.4.3. Other compilers are unsupported.

### How the edit works

```cpp
import std;
import serial_xml;

struct[[= serial_xml::name{"settings"}]] Settings {
  [[= serial_xml::attribute]] int revision;
  [[= serial_xml::name{"profile_name"}]] std::string profile;
};

int main() {
  constexpr std::string_view input =
      R"(<settings revision="3"><profile_name>Test &amp; QA</profile_name></settings>)";
  std::println("Input:  {}", input);
  auto settings = serial_xml::from_xml<Settings>(input);
  if (settings.revision != 3 || settings.profile != "Test & QA") {
    std::println("Unexpected settings values");
    return 1;
  }

  settings.revision = 4;
  const auto output = serial_xml::to_xml(settings, false);
  std::println("Output: {}", output);
  if (output != R"(<settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>)") {
    std::println("Unexpected settings XML");
    return 1;
  }
}
```

The writer builds XML from mapped fields. Comments, source formatting and unknown fields can be lost.

## Installation

Follow the [quick start](docs/quickstart.md) or [add SerialXML to a CMake project](docs/installation.md). Pin FetchContent to `v1.0.3` and link `serial_xml::serial_xml`.

## Benchmarks

See the [order benchmark results](docs/benchmarks.md) and [reproduction instructions](docs/benchmarking.md).

## Documentation

- <a id="serialization"></a>[Serialization](docs/serialization.md) and <a id="deserialization"></a>[deserialization](docs/deserialization.md)
- <a id="annotations"></a>[Annotations](docs/annotations.md) and [API reference](docs/api.rst)
- [Errors and XML limitations](docs/xml-input.md) and [round trips](docs/explanation/round-trips.md)
- <a id="examples"></a>[Examples](docs/examples.md) and [tutorials](docs/tutorials/index.md)

[Contributing](CONTRIBUTING.md) · [MIT license](LICENSE)
