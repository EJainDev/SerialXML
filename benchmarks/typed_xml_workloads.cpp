#include <pugixml.hpp>

import std;
import serial_xml;

namespace {
struct Label {
  [[= serial_xml::attribute]] std::string name;
  [[= serial_xml::text_content]] std::string value;
  bool operator==(const Label&) const = default;
};

struct[[= serial_xml::name{"resources"}]] Resources {
  [[ = serial_xml::raw, = serial_xml::iter{"string"} ]] std::vector<Label> labels;
  bool operator==(const Resources&) const = default;
};

struct Package {
  [[= serial_xml::attribute]] std::string id;
  [[= serial_xml::attribute]] std::string version;
  [[= serial_xml::attribute]] std::string targetFramework;
  bool operator==(const Package&) const = default;
};

struct[[= serial_xml::name{"packages"}]] Packages {
  [[ = serial_xml::raw, = serial_xml::iter{"package"} ]] std::vector<Package> entries;
  bool operator==(const Packages&) const = default;
};

struct Item {
  std::string title;
  std::string link;
  std::string description;
  bool operator==(const Item&) const = default;
};

struct Channel {
  std::string title;
  std::string link;
  std::string description;
  int ttl;
  [[ = serial_xml::raw, = serial_xml::iter{"item"} ]] std::vector<Item> items;
  bool operator==(const Channel&) const = default;
};

struct[[= serial_xml::name{"rss"}]] Feed {
  [[= serial_xml::attribute]] std::string version;
  Channel channel;
  bool operator==(const Feed&) const = default;
};

void require(bool ok, const char* message) {
  if (!ok) throw std::runtime_error(message);
}

void load(pugi::xml_document& doc, std::string_view input) {
  auto status =
      doc.load_buffer(input.data(), input.size(), pugi::parse_default, pugi::encoding_utf8);
  require(status, status.description());
}

std::string content(pugi::xml_node node) {
  require(node, "Missing element");
  std::string result;
  for (auto part : node.children()) {
    require(part.type() == pugi::node_pcdata || part.type() == pugi::node_cdata, "Nested markup");
    result += part.value();
  }
  return result;
}

std::string attr(pugi::xml_node node, const char* name) {
  auto value = node.attribute(name);
  require(value, name);
  return value.value();
}

void read(pugi::xml_node root, Resources& data) {
  for (auto label : root.children("string"))
    data.labels.push_back({attr(label, "name"), content(label)});
}

void read(pugi::xml_node root, Packages& data) {
  for (auto pkg : root.children("package"))
    data.entries.push_back({attr(pkg, "id"), attr(pkg, "version"), attr(pkg, "targetFramework")});
}

void read(pugi::xml_node root, Feed& data) {
  data.version = attr(root, "version");
  auto channel = root.child("channel");
  auto& out = data.channel;
  out.title = content(channel.child("title"));
  out.link = content(channel.child("link"));
  out.description = content(channel.child("description"));
  auto ttl = content(channel.child("ttl"));
  auto end = ttl.data() + ttl.size();
  auto [ptr, error] = std::from_chars(ttl.data(), end, out.ttl);
  require(ptr == end && error == std::errc{}, "Invalid ttl");
  for (auto item : channel.children("item"))
    out.items.push_back({content(item.child("title")), content(item.child("link")),
                         content(item.child("description"))});
}

void write(pugi::xml_node root, const Resources& data) {
  for (const auto& label : data.labels) {
    auto node = root.append_child("string");
    node.append_attribute("name") = label.name.c_str();
    node.text() = label.value.c_str();
  }
}

void write(pugi::xml_node root, const Packages& data) {
  for (const auto& pkg : data.entries) {
    auto node = root.append_child("package");
    node.append_attribute("id") = pkg.id.c_str();
    node.append_attribute("version") = pkg.version.c_str();
    node.append_attribute("targetFramework") = pkg.targetFramework.c_str();
  }
}

void write(pugi::xml_node root, const Feed& data) {
  root.append_attribute("version") = data.version.c_str();
  auto channel = root.append_child("channel");
  auto fields = [](pugi::xml_node node, const auto& record) {
    node.append_child("title").text() = record.title.c_str();
    node.append_child("link").text() = record.link.c_str();
    node.append_child("description").text() = record.description.c_str();
  };
  fields(channel, data.channel);
  channel.append_child("ttl").text() = data.channel.ttl;
  for (const auto& item : data.channel.items) fields(channel.append_child("item"), item);
}

struct Writer : pugi::xml_writer {
  std::string result;
  void write(const void* data, std::size_t size) override {
    result.append(static_cast<const char*>(data), size);
  }
};

std::string save(const pugi::xml_document& doc) {
  Writer sink;
  doc.save(sink, "", pugi::format_raw | pugi::format_no_declaration, pugi::encoding_utf8);
  return std::move(sink.result);
}

// Let the compiler see every result escape without timing a second traversal.
void consume(const auto& value) { asm volatile("" : : "g"(&value) : "memory"); }

template <class T>
void run(const char* name, const std::string& input, const T& expected, bool check) {
  auto serial_read = [](std::string_view xml) { return serial_xml::from_xml<T>(xml); };
  auto pugi_read = [&](std::string_view xml) {
    pugi::xml_document doc;
    load(doc, xml);
    auto root = doc.document_element();
    require(root.name() == std::string_view(name), "Wrong root");
    T result;
    read(root, result);
    return result;
  };
  auto serial_write = [&] { return serial_xml::to_xml(expected, false); };
  auto pugi_write = [&] {
    pugi::xml_document doc;
    write(doc.append_child(name), expected);
    return save(doc);
  };
  pugi::xml_document tree;
  load(tree, input);
  auto verify = [&](std::string_view xml) {
    require(serial_read(xml) == expected, "SerialXML mismatch");
    require(pugi_read(xml) == expected, "pugixml mismatch");
  };
  auto serial = serial_write();
  auto pugi = pugi_write();
  verify(input);
  verify(serial);
  verify(pugi);
  verify(save(tree));
  std::println("{} bytes in={} serial={} pugi={}", name, input.size(), serial.size(), pugi.size());
  if (check) return;

  using Clock = std::chrono::steady_clock;
  constexpr int trials = 9;
  const auto iterations = std::max(100uz, 2'000'000 / input.size());
  auto measure = [&](auto action) {
    auto start = Clock::now();
    for (std::size_t i = 0; i < iterations; ++i) action();
    return std::chrono::duration<double, std::nano>(Clock::now() - start).count() / iterations;
  };
  std::array<std::function<void()>, 6> actions{[&] { consume(serial_read(input)); },
                                               [&] { consume(pugi_read(input)); },
                                               [&] { consume(serial_write()); },
                                               [&] { consume(pugi_write()); },
                                               [&] {
                                                 pugi::xml_document doc;
                                                 load(doc, input);
                                                 consume(doc);
                                               },
                                               [&] { consume(save(tree)); }};
  std::array<std::array<double, trials>, 6> samples;
  for (auto& action : actions) measure(action);
  for (int trial = 0; trial < trials; ++trial) {
    for (std::size_t i = 0; i < actions.size(); ++i) {
      auto k = (i + trial) % actions.size();
      samples[k][trial] = measure(actions[k]);
    }
  }
  std::println("  median ns/document ({} x {})", trials, iterations);
  constexpr std::array names{"SerialXML read", "pugi read", "SerialXML write",
                             "pugi write",     "DOM load",  "DOM save"};
  for (std::size_t i = 0; i < samples.size(); ++i) {
    std::ranges::sort(samples[i]);
    std::println("  {:16} {:.0f}", names[i], samples[i][trials / 2]);
  }
}
}  // namespace

int main(int argc, char** argv) try {
  bool check = argc == 2 && std::string_view(argv[1]) == "--check";
  require(argc == 1 || check, "Usage: typed_xml_workloads [--check]");
  const std::string header = "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n";
  for (int count : {3, 128}) {
    std::println("{} records", count);
    Resources labels;
    Packages packages;
    Feed feed{"2.0", {"Trail news", "https://example.org/", "Weekend walks", 30, {}}};
    auto strings = header + "<resources>\n";
    auto config = header + "<packages>\n";
    auto rss = header + R"(<rss version="2.0"><channel><title>Trail news</title>
<link>https://example.org/</link><description>Weekend walks</description><ttl>30</ttl>
)";
    for (int i = 0; i < count; ++i) {
      auto n = std::to_string(i);
      strings +=
          "  <string name=\"hint_" + n + "\">Café &amp; <![CDATA[<map>]]> " + n + "</string>\n";
      labels.labels.push_back({"hint_" + n, "Café & <map> " + n});
      config +=
          "  <package id=\"Trail.Map" + n + "\" version=\"1.2.3\" targetFramework=\"net48\"/>\n";
      packages.entries.push_back({"Trail.Map" + n, "1.2.3", "net48"});
      rss += "<item><title>Route " + n + "</title><link>https://example.org/" + n +
             "</link><description><![CDATA[<p>Rock & ice</p>]]></description></item>\n";
      feed.channel.items.push_back({"Route " + n, "https://example.org/" + n, "<p>Rock & ice</p>"});
    }
    run("resources", strings + "</resources>", labels, check);
    run("packages", config + "</packages>", packages, check);
    run("rss", rss + "</channel></rss>", feed, check);
  }
} catch (const std::exception& error) {
  std::println("{}", error.what());
  return 1;
}
