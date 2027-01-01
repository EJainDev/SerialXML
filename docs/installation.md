<span id="install-serialxml"></span>

# Add SerialXML to a CMake project

To try the library without creating a project, run the [quick start](quickstart.md).
For an application, choose FetchContent or an installed package. Both expose `serial_xml::serial_xml`.

## Requirements

SerialXML requires C++26 reflection, annotations and `import std`. The project
and its presets require CMake 4.3.3 or newer. Both verified builds use
CMake 4.4.3 and Ninja.

| VS Code dev container | Tested compiler | Base image |
| --- | --- | --- |
| GCC 16.2 | GCC 16.2.0 with libstdc++ | `gcc:16.2.0-trixie` |
| Bloomberg clang-p2996 | Bloomberg Clang 21.0.0git (`f72d85e5`) with libc++ | `vsavkov/clang-p2996:amd64` |

For a local GCC build, start with GCC 16.1 or newer with reflection enabled.
In VS Code, select **Dev Containers: Reopen in Container** and choose either
configuration. Keep separate build directories and installation prefixes
for each compiler because their module files are incompatible.

### Bloomberg Clang

The Clang configuration pins the P2996 image to
`sha256:6672c4227b09efc7318695c17e8a8f696e193f451b52d885d220f593593dc1c8`.
Use this reflection fork with its matching libc++.

The Clang dev container sets `CXX=clang++`, `CXXFLAGS="-stdlib=libc++ -freflection-latest"`
and `LD_LIBRARY_PATH=/opt/p2996/clang/lib/x86_64-unknown-linux-gnu`.
From the checkout root inside that container, run

```sh
cmake -S . -B build/clang -G Ninja -DBUILD_TESTS=OFF -DBUILD_BENCHMARKS=OFF
cmake --build build/clang -j2
build/clang/examples/edit_settings
```

Keep these environment settings when configuring a separate consumer. Use
`import serial_xml;` and link `serial_xml::serial_xml` as on GCC.
This libc++ lacks `<simd>` and `<inplace_vector>`. Escaping uses the scalar
path and `std::inplace_vector` support requires a library that provides it.
Both CI jobs run the full test suite and check source and installed consumers.
The Clang job also runs the settings and deserialization examples.

## Create a consumer application

Create an empty application directory inside the selected container.
Save the following as `CMakeLists.txt`. It uses Git to fetch the tested
[SerialXML 1.0.5 checkout](https://github.com/EJainDev/SerialXML/commit/6232b5216d0ae5b18aa43541ddb8b55d3500d2a3)
by commit. The first configure needs network access. To use a local checkout,
add `-DFETCHCONTENT_SOURCE_DIR_SERIAL_XML=/absolute/path/to/SerialXML`
to the consumer configure command.

### Configure CMake FetchContent

```{literalinclude} _snippets/CMakeLists.txt
:language: cmake
:caption: CMakeLists.txt
```

## Add the application code

Save this program as `main.cpp` beside `CMakeLists.txt`.

```cpp
import std;
import serial_xml;

struct Record {
  int value;
};

int main() {
  const auto xml = serial_xml::to_xml(Record{42}, false);
  std::println("{}", xml);
  const auto restored = serial_xml::from_xml<Record>(xml);
  std::println("Restored value: {}", restored.value);
}
```

You now have both files needed for the consumer. `import serial_xml;` uses the
module built by CMake; linking the target supplies the reflection compiler options.

## Optional alternative: install from source

For FetchContent, skip to [building the consumer](#configure-and-build-the-consumer).
To install instead, start in the application directory in either dev container.
Set `SERIAL_XML_SOURCE_DIR` to the absolute path of the tested checkout from the
[quick start](quickstart.md). The following commands install the library under
the application directory.

```bash
prefix="$PWD/install-$CC"
cmake -S "$SERIAL_XML_SOURCE_DIR" -B "build-library-$CC" -G Ninja \
  -DBUILD_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_BENCHMARKS=OFF
cmake --build "build-library-$CC" -j2
cmake --install "build-library-$CC" --prefix "$prefix"
```

In your application's `CMakeLists.txt`, keep the compiler and module setup
through `project()`. Replace everything after it with the following lines.

```cmake
find_package(SerialXML 1.0.5 EXACT CONFIG REQUIRED)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE serial_xml::serial_xml)
```

## Configure and build the consumer

From the application directory, run these commands for FetchContent.
For the installed package, append `-DCMAKE_PREFIX_PATH="$prefix"` to the
first command in the same shell. Start with a fresh `build` directory
when switching compiler or integration method.

```bash
cmake -S . -B build -G Ninja
cmake --build build -j2
./build/my_app
```

The consumer program above prints:

```xml
<Record><value>42</value></Record>
```

```text
Restored value: 42
```

## Troubleshoot integration

| Symptom | Check |
| --- | --- |
| Reflection syntax is rejected | Use a supported GCC or Bloomberg Clang build with reflection enabled. |
| CMake rejects the experimental `import std` key | Match the opt-in key to your CMake version, before `project()`. The configuration above covers the repository's supported versions. |
| `serial_xml` cannot be imported | Link the executable to `serial_xml::serial_xml` and let CMake build the module. |
| A package cannot be found after source installation | Set `CMAKE_PREFIX_PATH` to the installation prefix. |
| Benchmarks fail while building the repository | Configure with `-DBUILD_BENCHMARKS=OFF` if Boost Serialization or cereal is unavailable. |

After changing the compiler, configure a new build directory to avoid reusing
module artifacts from another toolchain.
