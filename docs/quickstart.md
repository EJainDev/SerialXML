<span id="tutorial-your-first-xml-round-trip"></span>

# Quick start

Read an XML string, change one integer and write a new string. The `edit_settings` example checks both directions of the mapping.

## Run in the dev container

We tested GCC 16.2.0 and Bloomberg Clang 21.0.0git (`f72d85e5`, libc++) with CMake 4.4.3 and Ninja. The project minimum is CMake 4.3.3. For local builds, check the [compiler and standard library requirements](installation.md#requirements).

1. Install Docker and the VS Code Dev Containers extension. Start Docker.
2. Clone [SerialXML](https://github.com/EJainDev/SerialXML). To reproduce the tested 1.0.5 checkout, run `git checkout 6232b5216d0ae5b18aa43541ddb8b55d3500d2a3` in the clone.
3. Open the folder in VS Code. Choose **Dev Containers: Reopen in Container**, then select **GCC 16.2** or **Bloomberg clang-p2996**.
4. Run these commands from the repository root inside the container. Each container sets `CC` so the builds use separate directories.

```sh
cmake -S . -B "build/quick-$CC" -G Ninja -DBUILD_EXAMPLES=ON -DBUILD_TESTS=OFF -DBUILD_BENCHMARKS=OFF
cmake --build "build/quick-$CC" --target edit_settings --parallel 1
"./build/quick-$CC/examples/edit_settings"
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

## Compare with pugixml

For a settings file with a known shape, SerialXML uses the annotations above for both reading and writing. With [pugixml](https://pugixml.org/docs/manual.html), you can navigate the document tree directly. Here is where the same names appear when mapping to an owning object.

| Field | SerialXML declaration | pugixml read | pugixml write |
| --- | --- | --- | --- |
| Revision | `[[= serial_xml::attribute]] int revision;` | `root.attribute("revision").as_int()` | `node.append_attribute("revision") = s.revision;` |
| Profile | `[[= serial_xml::name{"profile_name"}]] std::string profile;` | `root.child_value("profile_name")` | `node.append_child("profile_name").text().set(s.profile.c_str());` |

This standalone pugixml program performs the same conversion for the valid input above. It checks parsing and output, but the accessors can return defaults for missing fields. Matching SerialXML’s [error behavior](xml-input.md) would require additional checks.

```cpp
#include <pugixml.hpp>
#include <iostream>
#include <sstream>
#include <string>

struct Settings {
  int revision;
  std::string profile;
};

int main() {
  const char* input =
      R"(<settings revision="3"><profile_name>Test &amp; QA</profile_name></settings>)";
  pugi::xml_document doc;
  if (!doc.load_string(input)) return 1;
  auto root = doc.child("settings");
  Settings s{root.attribute("revision").as_int(), root.child_value("profile_name")};
  if (s.revision != 3 || s.profile != "Test & QA") return 1;
  s.revision = 4;

  pugi::xml_document result;
  auto node = result.append_child("settings");
  node.append_attribute("revision") = s.revision;
  node.append_child("profile_name").text().set(s.profile.c_str());
  std::ostringstream out;
  result.save(out, "", pugi::format_raw | pugi::format_no_declaration);
  std::cout << "Input:  " << input << "\nOutput: " << out.str() << '\n';
  return out.str() != R"(<settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>)";
}
```

If you only need to edit the tree, use `root.attribute("revision").set_value(4)` and save `doc` directly. That keeps unrelated elements and avoids building a second tree. For applications that need typed objects, compare the [order benchmark](benchmarks.md) on a larger mapping.

## Continue learning

[Create a CMake application](installation.md) for the [tutorials](tutorials/index.md), or explore [reading](deserialization.md), [writing](serialization.md) and [annotation rules](annotations.md).
