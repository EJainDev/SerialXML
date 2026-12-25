<span id="benchmarks"></span>

# Benchmarks

## Recorded results

These historical measurements use [commit e79c965](https://github.com/EJainDev/SerialXML/commit/e79c965dd0fee37e46621cf1baca1de34735dc7c) from the 1.0.4 merge. The library and benchmark sources are identical at the package correction (`265c6f4`). The measurements used experimental GCC 17. They do not predict timings in the GCC 16 dev container.

Compared with `main` (`b4ef4fc`, v1.0.3), the merged branch took **54.7% less
time to serialize** and **9.3% less time to deserialize** the same order.
Both builds produced 708-byte SerialXML output and passed all round-trip checks.

| Operation | Main median (range), ns/order | Merged median (range), ns/order |
| --- | ---: | ---: |
| Serialize | 874.3 (859–913) | 396.4 (392–422) |
| Deserialize | 596.4 (590–603) | 540.7 (525–562) |

We ran five trials on main followed by five on the merged branch. Each median
summarizes five run averages. Lower times are better.

## Library comparison on the merged branch

| Library | Serialize (ns/order) | Deserialize (ns/order) | XML bytes |
| --- | ---: | ---: | ---: |
| **SerialXML** | **396.4** | **540.7** | 708 |
| pugixml | 1,564.8 | 947.1 | 671 |
| cereal | 8,113.7 | 3,209.9 | 936 |
| Boost.Serialization | 7,801.4 | 14,083.8 | 1,111 |

## Variation and relative time

The ranges show the lowest and highest run averages in ns/order. The ratios
divide each library’s median by SerialXML’s median for the same operation.
For example, pugixml took 1.75 times as long to read the order.

| Library | Write range | Read range | Write ratio | Read ratio |
| --- | ---: | ---: | ---: | ---: |
| SerialXML | 392–422 | 525–562 | 1.00× | 1.00× |
| pugixml | 1,516–1,632 | 928–1,026 | 3.95× | 1.75× |
| cereal | 7,927–8,162 | 3,118–3,320 | 20.47× | 5.94× |
| Boost.Serialization | 7,602–8,180 | 13,624–14,442 | 19.68× | 26.05× |

For an application that only changes an attribute, pugixml can edit the parsed tree directly. The comparison below requires a complete typed object in both directions. It measures neither a single node edit nor parser speed in isolation.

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
