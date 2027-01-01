module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:reader;

import std;
import :annotations;
import :formatting;
import :validation;
import :reflection;
import :metadata;
import :errors;
import :nodes;
import :conversion;
import :parser;

namespace serial_xml {
namespace detail {
// Constant schema names let the compiler specialize these comparisons.
[[gnu::always_inline]] inline const xml_node* child(const xml_node& node, std::string_view name) {
  const xml_node* found = nullptr;
  for (const auto& candidate : node.children) {
    if (candidate.name == name) {
      if (found) throw deserialization_error("Duplicate element: " + std::string(name));
      found = &candidate;
    }
  }
  return found;
}
std::string_view scalar_text(const xml_node& node) {
  if (!node.children.empty())
    throw deserialization_error("Unexpected nested element in " + std::string(node.name));
  if (node.text.empty()) return {};
  if (node.text.size() == 1) return node.text.front().value;
  std::size_t size = 0;
  for (const auto& part : node.text) size += part.value.size();
  auto* data = static_cast<char*>(node.resource->allocate_record(size, alignof(char)));
  auto* output = data;
  for (const auto& part : node.text) {
    std::memcpy(output, part.value.data(), part.value.size());
    output += part.value.size();
  }
  return {data, size};
}

// Share the lookup and diagnostic code across ordinary scalar fields.
std::string_view required_text(const xml_node& node, std::string_view name,
                               const xml_node* const* indexed) {
  auto selected = indexed ? *indexed : child(node, name);
  if (!selected)
    throw deserialization_error("Missing required member: " + std::string(node.name) + "." +
                                std::string(name));
  return scalar_text(*selected);
}

template <std::meta::info M, typename Annotation>
consteval bool annotated() {
  for (auto annotation : std::meta::annotations_of(M))
    if (annotation_is(std::meta::type_of(annotation), ^^Annotation)) return true;
  return false;
}

template <std::meta::info M>
consteval bool is_setter() {
  return is_annotated_setter(M);
}

// An explicit setter's value type is its single parameter, not its return type.
template <std::meta::info M>
consteval std::meta::info input_type() {
  if constexpr (is_setter<M>()) {
    static_assert(std::meta::is_function(M), "serial_xml::setter requires a member function");
    constexpr auto parameters = std::define_static_array(std::meta::parameters_of(M));
    static_assert(parameters.size() == 1, "serial_xml::setter requires exactly one parameter");
    static_assert(!std::meta::is_static_member(M),
                  "serial_xml::setter requires a non-static method");
    return std::meta::type_of(parameters[0]);
  } else
    return value_m_t<M>;
}

template <std::meta::info Getter, typename T>
consteval std::meta::info matching_setter() {
  auto getter_name = std::string(std::meta::identifier_of(Getter));
  std::string setter_name = "set_" + getter_name;
  if (getter_name.starts_with("get_"))
    setter_name = "set_" + getter_name.substr(4);
  else if (getter_name.starts_with("get") && getter_name.size() > 3 && getter_name[3] >= 'A' &&
           getter_name[3] <= 'Z')
    setter_name = "set" + getter_name.substr(3);
  std::meta::info found{};
  for (auto candidate : std::meta::members_of(^^T, std::meta::access_context::unprivileged())) {
    if (!std::meta::is_function(candidate) || !std::meta::has_identifier(candidate) ||
        std::meta::is_constructor(candidate) || std::meta::is_destructor(candidate) ||
        std::meta::is_static_member(candidate) || std::meta::is_const(candidate) ||
        std::meta::is_rvalue_reference_qualified(candidate))
      continue;
    auto id = std::meta::identifier_of(candidate);
    if (id != getter_name && id != setter_name) continue;
    auto parameters = std::meta::parameters_of(candidate);
    if (parameters.size() != 1) continue;
    if (std::meta::dealias(std::meta::remove_cvref(std::meta::type_of(parameters[0]))) !=
        std::meta::dealias(std::meta::remove_cvref(value_m_t<Getter>)))
      continue;
    if (found != std::meta::info{}) throw std::logic_error("Ambiguous setter for " + getter_name);
    found = candidate;
  }
  return found;
}

template <typename T, typename Schema = void>
void read_object(const xml_node& node, T& result);

template <typename T, bool Unpack>
T read_value(const xml_node& node) {
  if constexpr (Unpack) {
    T result{};
    read_object(node, result);
    return result;
  } else
    return from_string<T>(scalar_text(node));
}

template <typename T, bool Unpack>
T read_range(const xml_node& node, std::string_view item_name, bool raw = false) {
  std::size_t count = 0;
  for (const auto& item : node.children) {
    if (item.name == item_name)
      ++count;
    else if (!raw)
      throw deserialization_error("Unexpected range element: " + std::string(item.name));
  }
  if (!raw) {
    for (const auto& text : node.text)
      if (!trim(text.value).empty()) throw deserialization_error("Unexpected text in range");
  }
  auto item = node.children.begin();
  return make_range<T>(count, [&](std::size_t) {
    while (item->name != item_name) ++item;
    return read_value<typename T::value_type, Unpack>(*item++);
  });
}

}  // namespace detail

namespace detail {
template <std::meta::info M>
consteval bool has_xml_name() {
  for (auto annotation : std::meta::annotations_of(M)) {
    auto type = std::meta::type_of(annotation);
    if (std::meta::has_template_arguments(type) &&
        std::meta::template_of(type) == ^^serial_xml::name)
      return true;
  }
  return false;
}

template <std::meta::info M, std::meta::info Source>
consteval const char* input_member_name() {
  constexpr auto annotations = get_annotations<M, Source>();
  constexpr auto name = annotations.xml_name;
  if constexpr (is_setter<M>() && !has_xml_name<M>()) {
    std::string field_name(name);
    if (field_name.starts_with("set_"))
      field_name.erase(0, 4);
    else if (field_name.starts_with("set") && field_name.size() > 3 && field_name[3] >= 'A' &&
             field_name[3] <= 'Z') {
      field_name.erase(0, 3);
      field_name[0] = static_cast<char>(field_name[0] - 'A' + 'a');
    }
    return std::define_static_string(field_name);
  } else
    return name;
}

template <std::meta::info M, std::meta::info Source, typename V>
std::optional<V> read_member(const xml_node& node, std::size_t& cdata_index, bool& raw_scalar_seen,
                             const xml_node* const* indexed = nullptr) {
  constexpr auto a = get_annotations<M, Source>();
  constexpr bool attribute = a.is_attribute;
  constexpr bool cdata = a.is_cdata;
  constexpr bool no_iter = a.is_no_iter;
  constexpr bool raw = a.is_raw;
  constexpr bool unpack = a.is_unpack;
  constexpr auto formatter = get_format<M>();
  constexpr auto names = a.iter_names;
  constexpr bool excluded = a.exclude_empty;
  constexpr bool iterating =
      !attribute &&
      (names.first != nullptr || (is_stl_handled<^^V>() && !no_iter && !optional_type<V>::value));
  constexpr bool optional = annotated<M, decltype(serial_xml::optional)>();
  constexpr std::string_view field_name = input_member_name<M, Source>();
  static_assert(!(attribute && (cdata || raw || unpack)), "Invalid setter attribute annotations");
  static_assert(!(cdata && (raw || unpack || !no_iter)), "Invalid setter CDATA annotations");
  const xml_node* selected = nullptr;
  xml_node text_node(node.resource);
  if constexpr (attribute) {
    for (const auto& [key, value] : node.attributes) {
      if (key == field_name) {
        text_node.text.push_back(text_node.resource, {value, false});
        selected = &text_node;
      }
    }
  } else if constexpr (iterating) {
    constexpr bool item_unpack =
        names.first != nullptr
            ? unpack
            : unpack || (!std::formattable<typename V::value_type, char> && formatter.is_empty());
    std::string_view item_name = names.first != nullptr ? names.first : "element";
    if constexpr (raw) {
      if constexpr (optional) {
        if (std::ranges::none_of(node.children,
                                 [&](const auto& item) { return item.name == item_name; }))
          return std::nullopt;
      }
      return std::optional<V>{std::in_place, read_range<V, item_unpack>(node, item_name, true)};
    } else {
      std::string_view wrapper = names.second != nullptr ? names.second : field_name;
      selected = indexed ? *indexed : child(node, wrapper);
      if (selected)
        return std::optional<V>{std::in_place, read_range<V, item_unpack>(*selected, item_name)};
    }
  } else if constexpr (raw && !unpack && (!optional_type<V>::value || no_iter)) {
    if (raw_scalar_seen)
      throw deserialization_error("Multiple raw scalar members cannot be separated");
    raw_scalar_seen = true;
    if constexpr (annotated<M, decltype(serial_xml::text_content)>()) {
      if constexpr (optional) {
        if (node.text.empty()) return std::nullopt;
      }
      return std::optional<V>{std::in_place, scalar_text(node)};
    }
    for (const auto& part : node.text)
      if (!part.cdata) text_node.text.push_back(text_node.resource, part);
    if constexpr (optional) {
      if (text_node.text.empty()) return std::nullopt;
    }
    selected = &text_node;
  } else if constexpr (cdata && !(std::is_arithmetic_v<typename scalar_type<V>::type> &&
                                  formatter.is_empty())) {
    // to_xml emits CDATA directly into the parent, without a member tag.
    std::size_t current = 0;
    for (const auto& part : node.text) {
      if (part.cdata && current++ == cdata_index) {
        text_node.text.push_back(text_node.resource, part);
        selected = &text_node;
        ++cdata_index;
        break;
      }
    }
  } else
    selected = indexed ? *indexed : child(node, field_name);

  if (!selected) {
    if constexpr (optional)
      return std::nullopt;
    else if constexpr (optional_type<V>::value)
      return std::optional<V>{std::in_place, V{}};
    else if constexpr (excluded && iterating && names.first == nullptr && !attribute)
      return std::optional<V>{std::in_place, V{}};
    else
      throw deserialization_error("Missing required member: " + std::string(node.name) + "." +
                                  std::string(field_name));
  }
  if constexpr (iterating) {
    std::unreachable();  // A present range returned above; an absent range was handled above.
  } else if constexpr (optional_type<V>::value && unpack && !attribute) {
    using E = typename V::value_type;
    return std::optional<V>{std::in_place, read_value<E, true>(*selected)};
  } else
    return std::optional<V>{std::in_place, read_value < V, unpack && !attribute > (*selected)};
}

template <std::meta::info M, typename T>
consteval std::meta::info resolve_input_member() {
  if constexpr (!is_setter<M>())
    return resolve_member<M, T>();
  else if constexpr (std::meta::parent_of(M) == std::meta::dealias(^^T))
    return M;
  else {
    std::meta::info found{};
    for (auto candidate : std::meta::members_of(^^T, std::meta::access_context::unprivileged())) {
      if (!std::meta::is_function(candidate) || !std::meta::has_identifier(candidate) ||
          std::meta::is_constructor(candidate) || std::meta::is_destructor(candidate) ||
          std::meta::is_static_member(candidate) || std::meta::is_const(candidate) ||
          std::meta::is_rvalue_reference_qualified(candidate))
        continue;
      if (std::meta::identifier_of(candidate) == std::meta::identifier_of(M) &&
          std::meta::parameters_of(candidate).size() == 1) {
        if (found != std::meta::info{}) throw std::logic_error("Ambiguous mock setter");
        found = candidate;
      }
    }
    if (found == std::meta::info{}) throw std::logic_error("No accessible method for mock setter");
    return found;
  }
}

template <std::meta::info Setter, typename Schema>
consteval bool explicitly_selected_setter() {
  for (auto member : std::meta::members_of(^^Schema, std::meta::access_context::unprivileged())) {
    if (!std::meta::is_function(member) || !std::meta::has_identifier(member)) continue;
    for (auto annotation : std::meta::annotations_of(member)) {
      if (annotation_is(std::meta::type_of(annotation), ^^decltype(serial_xml::setter)) &&
          std::meta::identifier_of(member) == std::meta::identifier_of(Setter))
        return true;
    }
  }
  return false;
}

template <std::meta::info Setter, typename T, typename V>
void invoke_setter(T& result, V& value) {
  constexpr auto parameters = std::define_static_array(std::meta::parameters_of(Setter));
  constexpr auto parameter = std::meta::type_of(parameters.front());
  using P = [:parameter:];
  result.[:Setter:](std::forward<P>(value));
}

// Generate a static open-addressed name table for wide, flat mappings.
constexpr std::size_t member_hash(std::string_view key) {
  std::size_t h = 2166136261u;
  for (unsigned char c : key) h = (h ^ c) * 16777619u;
  return h;
}
template <std::size_t N>
struct member_index {
  std::array<const xml_node*, N> slots{};
  template <auto Fields>
  bool build(const xml_node& parent) {
    static constexpr auto names = [] consteval {
      std::array<std::string_view, N> keys{};
      for (std::size_t i = 0; i < N; ++i) keys[i] = Fields[i].second.xml_name;
      return keys;
    }();
    static constexpr auto table = [] consteval {
      std::array<std::size_t, 2 * N> result{};
      for (std::size_t i = 0; i < N; ++i) {
        auto bucket = member_hash(Fields[i].second.xml_name) % result.size();
        while (result[bucket]) bucket = (bucket + 1) % result.size();
        result[bucket] = i + 1;
      }
      return result;
    }();
    std::size_t expected = 0;
    for (auto& child : parent.children) {
      if (expected < N && child.name == names[expected]) {
        slots[expected++] = &child;
        continue;
      }
      for (auto bucket = member_hash(child.name) % table.size(); table[bucket];
           bucket = (bucket + 1) % table.size()) {
        auto i = table[bucket] - 1;
        if (child.name != names[i]) continue;
        // Let the normal reader report duplicates in assignment order.
        if (slots[i]) return false;
        slots[i] = &child;
        break;
      }
      expected = N;
    }
    return true;
  }
};

template <typename T, typename Schema>
void read_object(const xml_node& node, T& result) {
  using S = std::conditional_t<std::is_void_v<Schema>, T, Schema>;
  // Reuse serialization's annotation validation and mock field resolution.
  static constexpr auto fields = get_members<^^S, T>().second;
  constexpr bool indexable = [] consteval {
    if (fields.size() < 8) return false;
    for (std::size_t i = 0; i < fields.size(); ++i) {
      const auto& [member, a] = fields[i];
      if (std::meta::is_function(member) || a.is_raw || a.is_cdata || a.iter_names.first)
        return false;
      for (std::size_t j = 0; j < i; ++j)
        if (std::string_view(a.xml_name) == fields[j].second.xml_name) return false;
    }
    return true;
  }();
  member_index<indexable ? fields.size() : 0> index;
  bool indexed = false;
  if constexpr (indexable) indexed = index.template build<fields.data()>(node);
  std::size_t cdata_index = 0;
  bool raw_scalar_seen = false;
  static constexpr auto members =
      std::define_static_array(std::meta::members_of(^^S, std::meta::access_context::unprivileged()));
  template for (constexpr auto m : members) {
    if constexpr (!is_skipped_member(m) && (is_serializable_member(m) || is_setter<m>())) {
      constexpr auto source = resolve_input_member<m, T>();
      if constexpr (is_setter<m>()) {
        [[maybe_unused]] constexpr auto checked = input_type<m>();
        using V = value_t<source>;
        if (auto value = read_member<m, source, V>(node, cdata_index, raw_scalar_seen))
          invoke_setter<source>(result, *value);
      } else if constexpr (std::meta::is_function(source)) {
        constexpr auto setter = matching_setter<source, T>();
        if constexpr (setter != std::meta::info{}) {
          if constexpr (!explicitly_selected_setter<setter, S>()) {
            using V = value_t<source>;
            if (auto value = read_member<m, source, V>(node, cdata_index, raw_scalar_seen))
              invoke_setter<setter>(result, *value);
          }
        }
        // Read-only getters are serialization-only and intentionally ignored.
      } else {
        using V = value_t<source>;
        static_assert(
            requires { result.[:source:] = std::declval<V>(); },
            "Cannot modify XML data member: " + std::string(std::meta::identifier_of(source)));
        const xml_node* const* hit = nullptr;
        if constexpr (indexable) {
          constexpr auto slot = [=] consteval {
            for (std::size_t i = 0; i < fields.size(); ++i)
              if (fields[i].first == m) return i;
            return fields.size();
          }();
          if constexpr (slot < fields.size())
            if (indexed) hit = &index.slots[slot];
        }
        if constexpr (m == source && std::meta::is_nonstatic_data_member(m) &&
                      !has_annotations(m) &&
                      (std::is_arithmetic_v<V> || std::same_as<V, std::string>)) {
          constexpr auto key = std::meta::identifier_of(m);
          const auto text = required_text(node, key, hit);
          if constexpr (std::same_as<V, std::string>)
            result.[:source:].assign(text);
          else
            result.[:source:] = from_string<V>(text);
        } else if (auto value =
                       read_member<m, source, V>(node, cdata_index, raw_scalar_seen, hit)) {
          result.[:source:] = std::move(*value);
        }
      }
    }
  }
}
}  // namespace detail

namespace detail {
template <typename Schema, typename T>
void read_xml(T& result, std::string_view xml, const std::string& fixed_name) {
  xml_arena arena;
  xml_reader reader(xml);
  auto root = reader.read(arena);
  using S = std::conditional_t<std::is_void_v<Schema>, T, Schema>;
  auto expected = fixed_name.empty() ? root_name<T, S>() : fixed_name;
  if (!xml_name(expected)) throw std::invalid_argument("Invalid XML root name");
  if (root.name != expected)
    throw deserialization_error("Expected root element: " + std::string(expected));
  read_object<T, Schema>(root, result);
}
}  // namespace detail

// Snapshot aliased or general XML before modifying its owner. Parse before
// assignments; conversion/setter failures can leave a target partially updated.
export template <typename Schema = void, typename T>
  requires(std::is_class_v<T> && !std::convertible_to<T&, std::string_view>)
void from_xml(T& result, std::string_view xml, const std::string& fixed_name = "") {
  if constexpr (std::is_void_v<Schema> && !detail::direct_vector<T> &&
                detail::direct_mapping<T>()) {
    // A fixed name can itself be a field of the target.
    constexpr auto root = detail::root_name<T, T>();
    if (fixed_name.empty() && detail::xml_name(root)) {
      try {
        if (detail::xml_reader(xml).direct<true>(result, root)) {
          detail::xml_reader(xml).direct(result, root);
          return;
        }
      } catch (const deserialization_error&) {
        // Replay with the general reader for its diagnostics and error order.
      }
    }
  }
  const std::string stable_input(xml);
  detail::read_xml<Schema>(result, stable_input, fixed_name);
}

export template <typename T, typename Schema = void>
  requires(std::is_class_v<T> && std::default_initializable<T>)
T from_xml(std::string_view xml, const std::string& fixed_name = "") {
  T result{};
  if constexpr (std::is_void_v<Schema> && !std::same_as<T, std::string> &&
                !detail::direct_vector<T> &&
                (detail::direct_mapping<T>() ||
                 detail::record_mapping<T>() == detail::record_kind::with_list)) {
    auto expected = fixed_name.empty() ? detail::root_name<T, T>() : fixed_name;
    if (detail::xml_name(expected)) {
      try {
        if constexpr (detail::direct_mapping<T>()) {
          if (detail::xml_reader(xml).direct(result, expected)) return result;
        } else if (detail::xml_reader(xml).records(result, expected)) {
          return result;
        }
      } catch (const deserialization_error&) {
        // Replay through the general reader to preserve validation and error order.
      }
    }
  }
  detail::read_xml<Schema>(result, xml, fixed_name);
  return result;
}
}  // namespace serial_xml
