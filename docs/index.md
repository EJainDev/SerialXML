# SerialXML

```{image} ../assets/SerialXML.png
:alt: SerialXML — Modern C++ XML Serialization
:class: serialxml-banner
```

Read XML strings into typed C++26 objects with `from_xml`. Edit ordinary fields and call `to_xml` to write a new string.

<div class="start-links">
<a href="quickstart.html">Run the settings example <span aria-hidden="true">→</span></a>
<a href="installation.html">Add to CMake</a>
</div>

## Map your data

The [settings example](quickstart.md) changes one attribute. The reader decodes `&amp;` to `&` in memory and the writer escapes it again in XML.

```cpp
auto settings = serial_xml::from_xml<Settings>(input);
settings.revision = 4;
const auto output = serial_xml::to_xml(settings, false);
```

```xml
<settings revision="4"><profile_name>Test &amp; QA</profile_name></settings>
```

- **[Read XML](deserialization.md)** into a new object or update an existing one.
- **[Write XML](serialization.md)** with a declaration, as a fragment or with a different root name.
- **[Choose annotations](annotations.md)** for attributes, child names, optional values and collections.
- **[Handle errors and limitations](xml-input.md)** before relying on an update or a [round trip](explanation/round-trips.md).

## Find a working example

Follow the [tutorials](tutorials/index.md), choose a [task guide](how-to/index.md) or browse the [example targets](examples.md). For signatures and exceptions, open the [API reference](api.rst).

```{toctree}
:hidden:
:maxdepth: 2

quickstart
installation
serialization
deserialization
annotations
xml-input
api
examples
tutorials/index
how-to/index
reference/index
explanation/index
project/index
```

[Source](https://github.com/EJainDev/SerialXML) · [Issues](https://github.com/EJainDev/SerialXML/issues) · [Contribute](contributing.md)
