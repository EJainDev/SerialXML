module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:writer;

import std;
import :annotations;
import :formatting;
import :validation;
import :reflection;
import :metadata;
import :escaping;
import :attributes;
import :containers;

namespace serial_xml {
template <typename Schema, typename T>
  requires(std::is_class_v<T>)
void to_xml(const T& value, std::string& result, std::string& buffer, bool first,
            const std::string& fixed_name) {
  if (first) {
    result += "<?xml version=\"1.0\" encoding=\"UTF-8\"?>";
  }

  using schema_type = std::conditional_t<std::is_void_v<Schema>, T, Schema>;
  static constexpr auto M = std::meta::dealias(^^schema_type);

  const auto name =
      fixed_name.empty() ? detail::root_name<T, schema_type>() : std::string_view(fixed_name);
  if (!detail::xml_name(name)) throw std::invalid_argument("Invalid XML root name");
  result.push_back('<');
  result.append(name);

  static constexpr auto members = get_members<M, T>();
  static constexpr auto attribute_annotations = members.first;
  static constexpr auto child_annotations = members.second;

  template for (constexpr auto m_a : attribute_annotations) {
    static constexpr auto m = m_a.first;
    static constexpr auto source = resolve_member<m, T>();
    static constexpr auto is_std = is_stl_handled<value_m_t<source>>();
    static constexpr auto m_annotations = m_a.second;

    static constexpr auto formatter = get_format<m>();
    static constexpr auto m_name = m_annotations.xml_name;

    static constexpr auto view_name = std::string_view(m_name);

    static_assert(detail::xml_name(view_name), "Invalid XML name: " + std::string(view_name));

    if constexpr (is_std && std::meta::template_of(value_m_t<source>) == ^^std::optional) {
      handle_stl<true, false, true, false, false, false, m_name, formatter>(
          result, buffer, get_value<source>(value));
    } else {
      add_attribute<m_name, formatter>(result, buffer, get_value<source>(value));
    }
  }

  if constexpr (child_annotations.size() == 0) {
    result += "/>";
  } else {
    result += '>';
    const auto content_start = result.size();

    template for (constexpr auto m_a : child_annotations) {
      static constexpr auto m = m_a.first;
      static constexpr auto source = resolve_member<m, T>();
      static constexpr auto is_std = is_stl_handled<value_m_t<source>>();
      static constexpr auto m_annotations = m_a.second;

      static constexpr auto is_cdata = m_annotations.is_cdata;
      static constexpr auto is_no_iter = m_annotations.is_no_iter;
      static constexpr auto is_raw = m_annotations.is_raw;
      static constexpr auto is_unpack = m_annotations.is_unpack;

      static constexpr auto formatter = get_format<m>();
      static constexpr auto iter_names = m_annotations.iter_names;

      static constexpr auto m_name = m_annotations.xml_name;

      static constexpr auto is_exclude_on_empty = m_annotations.exclude_empty;

      static constexpr auto view_name = std::string_view(m_name);

      static_assert(detail::xml_name(view_name), "Invalid XML name: " + std::string(view_name));

      if constexpr (iter_names.first == nullptr && is_std && !is_no_iter) {
        handle_stl<false, is_cdata, is_no_iter, is_raw, is_exclude_on_empty, is_unpack, m_name,
                   formatter>(result, buffer, get_value<source>(value));
      } else {
        if constexpr (iter_names.first != nullptr && std::meta::is_class_type(value_m_t<source>) &&
                      std::ranges::range<value_t<source>>) {
          if constexpr (!is_raw) {
            result.push_back('<');
            result.append(iter_names.second);
            result.push_back('>');
          }

          auto&& range = get_value<source>(value);
          const auto start = result.size();
          for (const auto& item : range) {
            if constexpr (is_unpack) {
              const bool first_item = result.size() == start;
              to_xml(item, result, buffer, false, iter_names.first);
              // Estimate from the first serialized record, without re-running
              // getters. Bound speculative growth if the first item is huge.
              if constexpr (std::meta::has_template_arguments(value_m_t<source>) &&
                            std::meta::template_of(value_m_t<source>) == ^^std::vector) {
                if (first_item && range.size() > 4) {
                  auto bytes = result.size() - start;
                  auto per_item = std::min(bytes + bytes / 8, 1024uz);
                  if (range.size() <= (result.max_size() - start) / per_item)
                    result.reserve(start + per_item * range.size());
                }
              }
            } else {
              add_child<iter_names.first, is_cdata, formatter>(result, buffer, item);
            }
          }

          if constexpr (!is_raw) {
            result.append("</");
            result.append(iter_names.second);
            result.push_back('>');
          }
        } else if constexpr (is_unpack) {
          to_xml(get_value<source>(value), result, buffer, false, m_name);
        } else {
          if constexpr (is_raw) {
            detail::append_escaped(result,
                                   formatted_text<formatter>(buffer, get_value<source>(value)));
          } else {
            add_child<m_name, is_cdata, formatter>(result, buffer, get_value<source>(value));
          }
        }
      }
    }

    constexpr bool no_attributes = attribute_annotations.empty();
    if (result.size() == content_start && no_attributes) {
      result.pop_back();
      result.append("/>");
    } else {
      result.append("</");
      result.append(name);
      result.push_back('>');
    }
  }
}

export template <typename Schema = void, typename T>
  requires(std::is_class_v<T> && (std::is_void_v<Schema> || std::is_class_v<Schema>))
void to_xml_into(std::string& result, const T& value, bool first = true,
                 const std::string& fixed_name = "") {
  result.clear();
  std::string buffer;
  using S = std::conditional_t<std::is_void_v<Schema>, T, Schema>;
  static constexpr auto fields = get_members<std::meta::dealias(^^S), T>().second;
  // Budget for the declaration, root, and typical scalar fields. Only inspect
  // stored fields here, since getters must be evaluated exactly once.
  constexpr auto base_capacity = 26 + 16 * fields.size();
  const auto root = fixed_name.empty() ? detail::root_name<T, S>() : std::string_view(fixed_name);
  std::size_t capacity = base_capacity + (first ? 38 : 0) + 2 * root.size();
  template for (constexpr auto field : fields) {
    constexpr auto source = resolve_member<field.first, T>();
    if constexpr (std::meta::is_nonstatic_data_member(source)) {
      if constexpr (std::same_as<value_t<source>, std::string>) {
        capacity += value.[:source:].size();
      } else if constexpr (!field.second.is_no_iter &&
                           std::meta::has_template_arguments(value_m_t<source>) &&
                           std::meta::template_of(value_m_t<source>) == ^^std::vector) {
        const auto count = value.[:source:].size();
        if (!field.second.is_unpack || !field.second.iter_names.first || count <= 4)
          capacity += 20 * count;
      }
    }
  }
  result.reserve(capacity);
  to_xml<Schema>(value, result, buffer, first, fixed_name);
}

export template <typename Schema = void, typename T>
  requires(std::is_class_v<T> && (std::is_void_v<Schema> || std::is_class_v<Schema>))
auto to_xml(const T& value, bool first = true, const std::string& fixed_name = "") -> std::string {
  std::string result;
  to_xml_into<Schema>(result, value, first, fixed_name);
  return result;
}
}  // namespace serial_xml
