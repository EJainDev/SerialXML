<span id="tutorial-your-first-xml-round-trip"></span>

# Quick start

Read an XML string, change one integer and write a new string. The `edit_settings` example checks both directions of the mapping.

## Run in the dev container

Open the repository in a dev container. From the checkout root inside the container, run:

```sh
cmake -S . -B build/launch-103 -G Ninja -DBUILD_EXAMPLES=ON -DBUILD_TESTS=OFF -DBUILD_BENCHMARKS=OFF
cmake --build build/launch-103 --target edit_settings
./build/launch-103/examples/edit_settings
```

## Check the result

```text
Input:  <settings revision="3"><profile_name>Test &amp; QA</profile_name></settings>
Output: <settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>
```

A successful run exits with code zero. The reader decodes `&amp;` into a single ampersand. The writer escapes it again when it emits the child text.

## Completed program

```{literalinclude} ../examples/edit_settings.cpp
:language: cpp
:caption: examples/edit_settings.cpp
```

`name` maps the type to `settings` and the string member to `profile_name`. `attribute` moves `revision` onto the opening tag. Passing `false` to `to_xml` omits the XML declaration.

The output check covers this particular mapping. A [typed round trip](explanation/round-trips.md) can discard comments, whitespace between elements and unknown content.

## Continue learning

[Create a CMake application](installation.md) for the [tutorials](tutorials/index.md), or explore [reading](deserialization.md), [writing](serialization.md) and [annotation rules](annotations.md).
