module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:metadata;

import std;
import :annotations;
import :formatting;
import :validation;
import :reflection;

namespace serial_xml {
namespace detail {
template <typename T, typename Schema>
consteval std::string_view root_name() {
  constexpr auto type = std::meta::dealias(^^T);
  constexpr auto schema = std::meta::dealias(^^Schema);
  template for (constexpr auto annotation :
                std::define_static_array(std::meta::annotations_of(schema))) {
    constexpr auto a_type = std::meta::type_of(annotation);
    if constexpr (std::meta::has_template_arguments(a_type) &&
                  std::meta::template_of(a_type) == ^^serial_xml::name) {
      static constexpr auto a = std::meta::extract<typename[:a_type:]>(annotation);
      return std::define_static_string(a.value);
    }
  }
  if constexpr (std::meta::has_identifier(type))
    return std::meta::identifier_of(type);
  else if constexpr (std::meta::has_template_arguments(type)) {
    constexpr auto t = std::meta::template_of(type);
    if constexpr (std::meta::has_identifier(t)) return std::meta::identifier_of(t);
    return {};
  } else
    return {};
}
}  // namespace detail

consteval bool has_annotations(std::meta::info member) {
  return !std::meta::annotations_of(member).empty();
}

consteval bool is_skipped_member(std::meta::info member) {
  for (auto annotation : std::meta::annotations_of(member)) {
    if (annotation_is(std::meta::type_of(annotation), ^^decltype(::serial_xml::skip))) {
      return true;
    }
  }
  return false;
}

// A persistent, compile-time hash table. Build once per concrete target type, then
// resolve each mock member without expanding a target-member template loop.
struct member_map_entry {
  char const* identifier = nullptr;
  std::meta::info member{};
  bool ambiguous = false;
};

consteval std::size_t identifier_hash(std::string_view identifier) {
  std::size_t hash = 14695981039346656037ULL;
  for (unsigned char c : identifier) {
    hash = (hash ^ c) * 1099511628211ULL;
  }
  return hash;
}

template <typename T>
consteval auto make_string_to_field_map() {
  // Includes functions as well as fields. Inaccessible members and members that
  // cannot be read from a const object do not participate in serialization.
  auto members = std::meta::members_of(^^T, std::meta::access_context::unprivileged());
  std::size_t count = 0;
  for (auto member : members) {
    if (is_serializable_member(member)) {
      ++count;
    }
  }
  std::size_t capacity = 1;
  while (capacity < count * 2) {
    capacity *= 2;
  }
  std::vector<member_map_entry> entries(capacity);
  for (auto member : members) {
    if (!is_serializable_member(member)) {
      continue;
    }
    auto identifier = std::meta::identifier_of(member);
    auto index = identifier_hash(identifier) & (capacity - 1);
    while (entries[index].identifier != nullptr &&
           std::string_view(entries[index].identifier) != identifier) {
      index = (index + 1) & (capacity - 1);
    }
    if (entries[index].identifier == nullptr) {
      entries[index] = {std::define_static_string(identifier), member, false};
    } else {
      entries[index].ambiguous = true;
    }
  }
  return std::define_static_array(entries);
}

template <typename T>
constexpr auto string_to_field_map = make_string_to_field_map<T>();

template <typename T>
consteval member_map_entry find_member(std::string_view identifier) {
  constexpr auto entries = string_to_field_map<T>;
  auto index = identifier_hash(identifier) & (entries.size() - 1);
  while (entries[index].identifier != nullptr) {
    if (std::string_view(entries[index].identifier) == identifier) {
      return entries[index];
    }
    index = (index + 1) & (entries.size() - 1);
  }
  return {};
}

template <std::meta::info member, typename T>
consteval std::meta::info resolve_member() {
  if constexpr (std::meta::parent_of(member) == std::meta::dealias(^^T)) {
    return member;
  } else {
    constexpr auto identifier = std::meta::identifier_of(member);
    constexpr auto entry = find_member<T>(identifier);
    static_assert(
        entry.identifier != nullptr,
        "No accessible field or const getter for mock member: " + std::string(identifier));
    static_assert(!entry.ambiguous, "Ambiguous mock member: " + std::string(identifier));
    if constexpr (entry.identifier != nullptr) {
      static_assert(std::meta::is_function(member) == std::meta::is_function(entry.member),
                    "Mock member must match a field or a const getter: " + std::string(identifier));
    }
    return entry.member;
  }
}

template <std::meta::info container, typename T>
consteval auto get_members() {
  static constexpr auto members = std::define_static_array(
      std::meta::members_of(container, std::meta::access_context::unprivileged()));

  using entry = std::pair<std::meta::info, member_metadata>;
  std::vector<entry> child_annotations, attribute_annotations;

  template for (constexpr auto m : members) {
    // A skipped placeholder need not exist on the target.
    if constexpr (is_serializable_member(m) && !is_skipped_member(m)) {
      static constexpr auto source = resolve_member<m, T>();
      static constexpr auto m_annotations = get_annotations<m, source>();

      // Invalid attribute combinations
      static_assert(
          !(m_annotations.is_attribute && m_annotations.is_unpack),
          "Cannot have both serial_xml::attribute and serial_xml::unpack annotations on the "
          "same member. If you did not add the unpack annotation, add the "
          "serial_xml::no_unpack annotation to the member. Member name: " +
              std::string(std::meta::identifier_of(m)));

      static_assert(
          !(m_annotations.is_attribute && m_annotations.is_cdata),
          "Cannot have both serial_xml::attribute and serial_xml::cdata annotations on the "
          "same member. Member name: " +
              std::string(std::meta::identifier_of(m)));

      static_assert(!(m_annotations.is_attribute && m_annotations.is_raw),
                    "Cannot have both serial_xml::attribute and serial_xml::raw annotations on the "
                    "same member. Member name: " +
                        std::string(std::meta::identifier_of(m)));

      // Invalid child combinations
      static_assert(!(m_annotations.is_cdata && m_annotations.is_raw),
                    "Cannot have both serial_xml::cdata and serial_xml::raw annotations on the "
                    "same member. Member name: " +
                        std::string(std::meta::identifier_of(m)));
      static_assert(!(m_annotations.is_cdata && m_annotations.is_unpack),
                    "Cannot have both serial_xml::cdata and serial_xml::unpack annotations on the "
                    "same member. Member name: " +
                        std::string(std::meta::identifier_of(m)));
      static_assert(!(m_annotations.is_cdata && !m_annotations.is_no_iter),
                    "Cannot have both the serial_xml::cdata annotation and iteration on the "
                    "same member. Member name: " +
                        std::string(std::meta::identifier_of(m)));

      if constexpr (m_annotations.is_skip) {
        continue;
      }

      auto& fields = m_annotations.is_attribute ? attribute_annotations : child_annotations;
      fields.emplace_back(m, m_annotations);
    }
  }

  return std::make_pair(std::define_static_array(attribute_annotations),
                        std::define_static_array(child_annotations));
}
}  // namespace serial_xml
