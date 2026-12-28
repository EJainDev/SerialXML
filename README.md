# SerialXML v1.0.5

![SerialXML — Modern C++ XML Serialization](assets/SerialXML.png)

SerialXML maps XML strings to typed C++26 objects and writes those objects back to XML strings. With `import serial_xml;`, reflection maps members by name and annotations customize the XML.

Choose SerialXML when a C++ type defines the XML you want to read and write. Declare the mapping once and use it in both directions. Choose [pugixml](https://pugixml.org/docs/manual.html) when you want to query a document with XPath or edit a node while keeping unrelated elements. [Compare the same edit in both libraries](docs/quickstart.md#compare-with-pugixml).

## Quick start

[Edit settings](examples/edit_settings.cpp) reads literal XML, checks that the values are `3` and `"Test & QA"`, then changes only the revision.

```text
Input:  <settings revision="3"><profile_name>Test &amp; QA</profile_name></settings>
Output: <settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>
```

1. Install Docker and the VS Code Dev Containers extension. Start Docker.
2. Clone [SerialXML](https://github.com/EJainDev/SerialXML). To reproduce the tested 1.0.5 checkout, run `git checkout 6232b5216d0ae5b18aa43541ddb8b55d3500d2a3` in the clone.
3. Open the folder in VS Code. Choose **Dev Containers: Reopen in Container**, then select **GCC 16.2** or **Bloomberg clang-p2996**.
4. Run these commands from the repository root inside the container. Each container sets `CC` so the builds use separate directories.

```sh
cmake -S . -B "build/quick-$CC" -G Ninja -DBUILD_EXAMPLES=ON -DBUILD_TESTS=OFF -DBUILD_BENCHMARKS=OFF
cmake --build "build/quick-$CC" --target edit_settings --parallel 1
"./build/quick-$CC/examples/edit_settings"
```

**Tested toolchains** include GCC 16.2.0 and [Bloomberg Clang 21.0.0git](docs/installation.md#bloomberg-clang) (`f72d85e5`, libc++), both with CMake 4.4.3 and Ninja. SerialXML requires CMake 4.3.3 or newer and a C++26 toolchain with reflection, annotations and `import std`.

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

Follow the [quick start](docs/quickstart.md) or [add SerialXML to a CMake project](docs/installation.md). Use the [pinned FetchContent configuration](docs/_snippets/CMakeLists.txt) and link `serial_xml::serial_xml`.

## Benchmarks

On one three-item order, median write/read times were **396/541 ns** for SerialXML and **1,565/947 ns** for manual pugixml object mapping. This historical GCC 17 experiment measured whole conversions, including construction of the output string or object. For hardware, versions and limits, see the [order benchmark results](docs/benchmarks.md) and [reproduction instructions](docs/benchmarking.md).

## Documentation

- <a id="serialization"></a>[Serialization](docs/serialization.md) and <a id="deserialization"></a>[deserialization](docs/deserialization.md)
- <a id="annotations"></a>[Annotations](docs/annotations.md) and [API reference](docs/api.rst)
- [Errors and XML limitations](docs/xml-input.md) and [round trips](docs/explanation/round-trips.md)
- <a id="examples"></a>[Examples](docs/examples.md) and [tutorials](docs/tutorials/index.md)

[Contributing](CONTRIBUTING.md) · [MIT license](LICENSE)
