# Run the benchmarks

Measure serialization and deserialization on the repository’s order workload.
The executable verifies round trips before timing and reports timings per order.
Use a release build so compiler optimization is enabled.

## Prepare the build

Use a GCC build with C++26 reflection, CMake 4.3.3 or newer, Ninja,
Boost.Serialization and cereal. CMake fetches pugixml 1.16. Check
`g++ --version` first. If your reflection compiler has a different name, append
`-DCMAKE_CXX_COMPILER=/path/to/compiler` to the configure command in a fresh
build directory. The [recorded run](benchmarks.md) used `/usr/local/bin/g++-16`,
which reported experimental GCC 17.
For the same source as the recorded run, use a separate checkout at `e79c965dd0fee37e46621cf1baca1de34735dc7c`. Match the [measurement environment](benchmarks.md#measurement-environment) and stop other heavy workloads before timing.

From the repository root, configure the release build with tests and benchmarks:

```bash
cmake --preset release-test-gcc -DBUILD_BENCHMARKS=ON
```

If configuration cannot find a required dependency, install it before continuing.
Disabling benchmarks would omit the executable you need for this task.

## Build and validate the workload

```bash
cmake --build --preset build-release-test
ctest --test-dir build/release --output-on-failure
```

Continue after the build and tests succeed. The benchmark also checks its own
round-trip results before recording measurements, so an invalid conversion is
reported before timing begins.

## Run a measurement

Run without CPU pinning first:

```bash
./build/release/benchmarks/xml_serialization_benchmarks 100000 1000
```

The first argument requests 100,000 measured iterations; the second requests
1,000 warm-up iterations. These are also the defaults if you omit both arguments.
Output compares SerialXML, Boost.Serialization, cereal, and pugixml for the same
logical order workload. Smaller nanoseconds-per-order values indicate less time
spent per operation.

## Repeat with a fixed CPU

On Linux, find the CPUs available to your process:

```bash
taskset -pc $$
```

Choose a CPU from that list. For example, if CPU 4 is available:

```bash
for run in 1 2 3 4 5; do
  taskset -c 4 ./build/release/benchmarks/xml_serialization_benchmarks 100000 1000
done
```

Run the measurements sequentially and compare the median of each library’s five
results. Record the CPU model, compiler version, build options, and iteration
counts with your measurements. Hardware, compiler settings, and XML shape affect
both absolute timings and relative performance.

The libraries emit different archive metadata and container names. Compare time
per logical order rather than XML bytes per second. Describe the [workload](benchmarks.md) and environment alongside each result.

## Typed XML workloads

After the release configuration above, run the following from the repository root.

```bash
cmake --build build/release --target typed_xml_workloads
./build/release/benchmarks/typed_xml_workloads --check
taskset -c 4 ./build/release/benchmarks/typed_xml_workloads
```

Choose an available CPU or omit `taskset`. The check also runs as
`TypedXml.Workloads` when both tests and benchmarks are enabled.

### Fixture provenance

The generator in `benchmarks/typed_xml_workloads.cpp` builds original UTF-8
examples and expected objects locally under the repository license. Only the
format conventions come from these public references.

- [Android string resources](https://developer.android.com/guide/topics/resources/string-resource)
  pair a name attribute with localized text. These labels mix entity references
  and CDATA. Android formatting, styled spans and resource compilation are outside the test.
- [NuGet packages.config](https://learn.microsoft.com/en-us/nuget/reference/packages-config)
  uses empty elements with package ID, version and target framework attributes.
  The invented package IDs need no registry access.
- [RSS 2.0](https://www.rssboard.org/rss-specification) nests repeated items in
  a channel with a numeric TTL. Descriptions contain HTML as text.

Each subset has 3 and 128 records with deterministic names. These are repeatable
shape tests, not samples of production size distributions or schema validators.

### What is timed

Both readers take the same immutable bytes and build the same owning structs.
The pugixml adapter includes DOM construction, traversal, copies and conversion.
Both writers start from those structs and return a new compact UTF-8 string
without a declaration. The pugixml writer builds a fresh DOM. DOM load and
save are separate reference costs for loading a tree and saving a preloaded tree.
They skip object mapping. Destruction is included. Generation, file I/O and
checks are outside the timed loops.

Each reader must recover every expected field from the input, both typed
outputs and the saved DOM. This allows lexical differences such as CDATA
boundaries. The manual adapter targets these valid fixtures. It does not
replicate SerialXML's duplicate checks or malformed-input diagnostics.

With SerialXML the annotations on the model drive both directions. For example,
`text_content` collects a label's text and CDATA alongside its name. Changing
the model requires a reflection-capable rebuild. The pugixml adapter maintains
two explicit mappings but can edit a single node and retain unrelated elements
without modeling them. SerialXML rewrites only the mapped data.

### Example release run

#### Intel Core 7 240H

The baseline is `acb744e`, the typed workload branch with v1.0.5 integrated.
Both builds used the same generated inputs, pugixml 1.16, GCC 16.2.0 and
`-O3 -DNDEBUG -std=gnu++26 -freflection -fno-module-lazy` on Linux CPU 4
with the Balanced power profile. Both passed `--check`.

Times are nanoseconds per document. Each cell is the median of seven process
medians. The two builds alternated which ran first in each pair. Each process
warmed up each action for one batch and rotated the order over nine batches
of `max(100, floor(2000000 / input_bytes))` calls. The arrows show SerialXML
before and after. The pugixml columns use the same runs as the optimized build.

| Format | Records | SerialXML read | pugi read | SerialXML write | pugi write | DOM load | DOM save |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Android | 3 | 1295 → 828 | 970 | 413 → 364 | 799 | 440 | 451 |
| NuGet | 3 | 1339 → 658 | 794 | 371 → 303 | 827 | 353 | 345 |
| RSS | 3 | 1987 → 1432 | 1974 | 894 → 804 | 1996 | 723 | 855 |
| Android | 128 | 46515 → 33952 | 35703 | 13762 → 12595 | 24500 | 11547 | 14640 |
| NuGet | 128 | 43953 → 19968 | 22720 | 11428 → 8458 | 27379 | 8256 | 10655 |
| RSS | 128 | 51689 → 43206 | 53417 | 20273 → 17925 | 51020 | 16600 | 21672 |

SerialXML took less time than the typed pugixml adapter in all seven runs
for each read and write. The closest comparison was the 128-record Android
read, with a 4.9% lower median. The ranges overlap (32355–37828 ns for
SerialXML and 34036–40994 ns for pugixml). These results apply to these
fixtures and this machine.

Separate CPU sampling on the larger inputs showed time in tree construction,
text decoding and object mapping on reads, and in escaping on writes. The
optimized reader fills eligible ordered records directly and retries the
general reader when the layout differs. The writer skips entity lookups for
ordinary ASCII and estimates vector output capacity from the first record.

Peak live heap bytes for one warmed operation include the returned object
or string. A separate profiling build tracked glibc allocation sizes and
frees, excluding fixtures, stack and library mappings.

| Format | Records | SerialXML read | pugi read | SerialXML write | pugi write |
| --- | ---: | ---: | ---: | ---: | ---: |
| Android | 3 | 200 | 33440 | 384 | 32976 |
| NuGet | 3 | 296 | 33648 | 368 | 33008 |
| RSS | 3 | 576 | 34232 | 1168 | 33328 |
| Android | 128 | 44432 → 12920 | 88736 | 15744 → 8224 | 45064 |
| NuGet | 128 | 63240 → 12296 | 60272 | 15728 → 9616 | 90128 |
| RSS | 128 | 73520 → 22576 | 105888 | 36880 → 19104 | 147400 |

A single value in a SerialXML column means the peak was unchanged. For a
separate process measurement, a stripped SerialXML-only driver generated
all six fixtures, read each once and wrote each expected object once. Its
file size fell from 252576 to 244384 bytes. Median peak resident memory
(`wait4` over seven executions per build) fell from 3940 to 3708 KiB.
This includes the fixtures, executable and runtime and varies across runs.
The unstripped benchmark containing both libraries shrank from 601712 to
599064 bytes. These sizes depend on which types the program instantiates.

#### Earlier shared VM run

Median nanoseconds per document on a shared AMD EPYC 9V74 VM, Linux CPU 4,
GCC 16.2.0, `-O3 -DNDEBUG`, pugixml 1.16. Each cell is the median of five
process medians. Each process warms each action for one batch, then rotates
their order for nine batches of `max(100, floor(2000000 / input_bytes))` calls.
The two builds ran sequentially, alternating which ran first.

| Format | Records | Input bytes | SerialXML read | pugi read | SerialXML write | pugi write | DOM load | DOM save |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Android | 3 | 258 | 882 | 715 | 282 | 626 | 272 | 347 |
| NuGet | 3 | 268 | 780 | 564 | 230 | 655 | 211 | 289 |
| RSS | 3 | 574 | 1206 | 1365 | 547 | 1474 | 430 | 586 |
| Android | 128 | 8675 | 30892 | 23523 | 9802 | 18945 | 7139 | 8863 |
| NuGet | 128 | 9039 | 26750 | 16783 | 7726 | 21406 | 5073 | 6985 |
| RSS | 128 | 16616 | 35525 | 41848 | 13606 | 39338 | 10565 | 14926 |

SerialXML wrote faster in all six cases. The pugixml adapter read Android and
NuGet faster, while SerialXML read RSS faster. These results depend on the
adapter and machine. For example, the five Android 3-record SerialXML read
medians ranged from 831 to 1299 ns.

To isolate declaration parsing, compare the same target at `5dfc7e4` and
`ba76ba1` in separate builds. The earlier reader used a vector of owning
strings for declaration fields. Its 3-record medians were 896, 913 and 1353 ns
for Android, NuGet and RSS respectively. Fixed storage removes that allocation,
but timing differences overlap run-to-run variation. At 128 Android records
the earlier median was slightly lower (30684 ns).
