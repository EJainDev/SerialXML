<span id="install-serialxml"></span>

# Add SerialXML to a CMake project

To try the library without creating a project, run the [quick start](quickstart.md).
For an application, choose FetchContent or an installed package. Both expose `serial_xml::serial_xml`.

## Requirements

| Component | Minimum version | Notes |
| --- | --- | --- |
| Compiler | GCC 16.1 | C++26 reflection, annotations, and SIMD |
| CMake | 4.3.3 | Enable experimental `import std` before `project()` |
| Build system | Ninja | Used by the repository presets |
| C++ standard | 26 | Required by the library |

The dev container uses GCC 16.2.0 and CMake 4.4.3.

### Bloomberg Clang

This branch also builds with Bloomberg Clang 21.0.0git (commit `f72d85e5`) in
`vsavkov/clang-p2996:amd64`. The tested image digest is
`sha256:6672c4227b09efc7318695c17e8a8f696e193f451b52d885d220f593593dc1c8`.
Use this checkout for Clang. The older revision pinned in the GCC example below
predates these changes.

From the checkout root, run the following in a disposable container with the
source mounted read-only at `/src`. The image includes `clang-scan-deps` and
libc++ module sources. Set the compiler flags before configuring so CMake builds
the standard module with the same options as the library and its consumers.

```sh
docker run --rm -it -v "$PWD:/src:ro" vsavkov/clang-p2996:amd64 bash
```

Inside the container, run

```sh
apt-get update
apt-get install -y --no-install-recommends ninja-build python3-pip
pip3 install --target /tmp/tools cmake==4.3.4
export PATH=/tmp/tools/cmake/data/bin:$PATH
export LD_LIBRARY_PATH=/opt/p2996/clang/lib/x86_64-unknown-linux-gnu
export CXX=clang++
export CXXFLAGS="-stdlib=libc++ -freflection-latest"
export CMAKE_BUILD_PARALLEL_LEVEL=1
cmake -S /src -B /tmp/build -G Ninja -DBUILD_BENCHMARKS=OFF
cmake --build /tmp/build
/tmp/build/examples/edit_settings
cmake -DSERIAL_XML_SOURCE_DIR=/src -DSERIAL_XML_BINARY_DIR=/tmp/build -P /src/tests/consumer/run.cmake
```

Keep these environment settings when configuring a separate consumer. Use
`import serial_xml;` and link `serial_xml::serial_xml` as on GCC.
This libc++ lacks `<simd>` and `<inplace_vector>`. Escaping uses the scalar
path and `std::inplace_vector` support requires a library that provides it.
The Clang CI job checks the examples and source and installed consumers.
The GCC job runs the full unit suite.

## Create a consumer application

Create an empty application directory. FetchContent needs Git and network access on the first configure. The existing `v1.0.4` tag reports package version 1.0.3. Both paths below pin commit `265c6f4`, which corrects the package version to 1.0.4. Save this complete configuration as
`CMakeLists.txt`; it selects C++26, enables standard-library modules, fetches
SerialXML, and links the executable to its exported target.

### Configure CMake FetchContent

```{literalinclude} _snippets/CMakeLists.txt
:language: cmake
:caption: CMakeLists.txt
```

## Add the application code

Save this program as `main.cpp` beside `CMakeLists.txt`:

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

If you used FetchContent, skip to [building the consumer](#configure-and-build-the-consumer).

```bash
git clone https://github.com/EJainDev/SerialXML.git
cd SerialXML
git checkout --detach 265c6f4b6556be5d899a4ca04db21469299133ee

cmake --preset release-gcc -DBUILD_EXAMPLES=OFF -DBUILD_BENCHMARKS=OFF
cmake --build --preset build-release
cmake --install build/release --prefix "$HOME/.local"
```

Use the same compiler and standard-module setup shown above, then replace the
section from `include(FetchContent)` through the end of the file with:

```cmake
find_package(SerialXML 1.0.4 EXACT CONFIG REQUIRED)
add_executable(my_app main.cpp)
target_link_libraries(my_app PRIVATE serial_xml::serial_xml)
```

Configure your application with `-DCMAKE_PREFIX_PATH="$HOME/.local"` for this
install prefix.
Reflection compiler options and the C++26 requirement propagate from the library target.
FetchContent builds default to disabling examples and benchmarks when embedded.

## Configure and build the consumer

Save the CMake configuration as `CMakeLists.txt` alongside your `main.cpp`.
With the required GCC selected as your C++ compiler, run:

```bash
cmake -S . -B build -G Ninja
cmake --build build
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
