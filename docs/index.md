# SerialXML

<div class="mapping">
<div><b>XML input</b><code>&lt;settings revision="<mark>3</mark>"&gt;<br>&nbsp; &lt;profile_name&gt;Test &amp;amp; QA&lt;/profile_name&gt;<br>&lt;/settings&gt;</code></div>
<div><b>C++26</b><code>settings.revision = <mark>4</mark>;</code></div>
<div><b>XML output</b><code>&lt;settings revision="<mark>4</mark>"&gt;<br>&nbsp; &lt;profile_name&gt;Test &amp;amp; QA&lt;/profile_name&gt;<br>&lt;/settings&gt;</code></div>
</div>

Read XML strings into C++ objects with `from_xml`. Edit ordinary fields and call `to_xml` to write a new string. C++26 reflection supplies the default mapping.

[Run the settings example →](quickstart.md) · [Add SerialXML to CMake](installation.md)

## Map your data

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
