# Benchmarks

## Recorded results

SerialXML serialized an order in **364.8 ns** and deserialized it in **491.0 ns**
at the median. Each value below is the median of five run averages. Lower times
are better.

| Library | Serialize (ns/order) | Deserialize (ns/order) | XML bytes |
| --- | ---: | ---: | ---: |
| **SerialXML** | **364.8** | **491.0** | 708 |
| pugixml | 1,434.7 | 871.6 | 671 |
| cereal | 7,412.8 | 3,041.5 | 936 |
| Boost.Serialization | 7,142.8 | 12,485.5 | 1,111 |

## Variation and relative time

The ranges show the lowest and highest run averages in ns/order. The ratios
divide each library’s median by SerialXML’s median for the same operation.
For example, pugixml took 1.78 times as long to read the order.

| Library | Write range | Read range | Write ratio | Read ratio |
| --- | ---: | ---: | ---: | ---: |
| SerialXML | 360–414 | 489–503 | 1.00× | 1.00× |
| pugixml | 1,425–1,438 | 865–910 | 3.93× | 1.78× |
| cereal | 7,329–7,500 | 2,985–3,126 | 20.32× | 6.19× |
| Boost.Serialization | 7,024–7,508 | 12,467–13,076 | 19.58× | 25.43× |

## Workload

The benchmark checks that all four libraries round-trip the same order with a
customer, shipping address, three line items and four integer tags. Each write
produces a complete XML string. Each read starts with the library’s own XML
prepared outside the timed loop and includes parsing, numeric conversion and
construction of a new owning object. The timed loops also destroy the results.

SerialXML uses the value-returning APIs. These timings exclude caller-managed
buffer reuse. The pugixml implementation maps fields by hand through its DOM.
Archive metadata and tag names vary, so XML bytes describe output size only.
The benchmark measures elapsed time per logical order. It does not measure
heap usage or compilation time.

## Measurement environment

- Intel Core 7 240H, 32 GB (2 × 16 GB) DDR5 at 5,600 MT/s
- Linux 7.0.0-44-generic, logical CPU 4, powersave governor
- GCC 17.0.0 20260501 (experimental, installed as `g++-16`), CMake 4.5.1, Ninja
- Release build with `-O3 -DNDEBUG -std=gnu++26 -freflection -fno-module-lazy`
- Boost.Serialization 1.90.0, cereal 1.3.2 and pugixml 1.16
- Five sequential runs, each with 1,000 warm-ups and 100,000 timed iterations
  per library and operation, in the executable’s fixed order

These results apply to this workload and build. Other data shapes, compilers
and CPU power settings can change the rankings. See [Run the benchmarks](benchmarking.md)
to reproduce the comparison.
