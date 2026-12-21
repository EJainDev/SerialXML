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

  static constexpr auto annotations = std::define_static_array(std::meta::annotations_of(M));

  if (!fixed_name.empty()) {
    buffer = fixed_name;
  } else {
    buffer.clear();
    template for (constexpr auto a : annotations) {
      if constexpr (std::meta::has_template_arguments(std::meta::type_of(a)) &&
                    std::meta::template_of(std::meta::type_of(a)) == ^^::serial_xml::name) {
        static constexpr auto temp_name = std::meta::extract<typename[:std::meta::type_of(a):]>(a);
        buffer = std::string(temp_name.value);
      }
    }
    if (buffer.empty()) {
      if constexpr (std::meta::has_identifier(std::meta::dealias(^^T))) {
        static constexpr auto temp_name = std::meta::identifier_of(std::meta::dealias(^^T));
        buffer = std::string(temp_name);
      } else if constexpr (std::meta::has_template_arguments(std::meta::dealias(^^T))) {
        static constexpr auto type_template = std::meta::template_of(std::meta::dealias(^^T));
        if constexpr (std::meta::has_identifier(type_template)) {
          buffer = std::string(std::meta::identifier_of(type_template));
        }
      }
    }
  }

  if (!detail::xml_name(buffer)) throw std::invalid_argument("Invalid XML root name");
  std::string name{buffer};
  std::format_to(std::back_inserter(result), "<{}", name);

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

          for (const auto& item : get_value<source>(value)) {
            if constexpr (is_unpack) {
              to_xml(item, result, buffer, false, iter_names.first);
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
            buffer = format_value<formatter>(get_value<source>(value));

            auto padded_size = get_escape_bitmask(buffer);

            auto num_escapes = count_escapes(padded_size);

            const auto original_size = result.size();
            result.resize_and_overwrite(
                original_size + buffer.size() + (num_escapes * 5), [&](char* buf, std::size_t) {
                  buf += original_size;

                  return original_size + copy_with_escapes(buf, buffer, padded_size);
                });
          } else {
            add_child<m_name, is_cdata, formatter>(result, buffer, get_value<source>(value));
          }
        }
      }
    }

    if (std::string_view(result).substr(result.size() - name.size() - 2, name.size() + 2) ==
        std::string("<") + name + ">") {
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
auto to_xml(const T& value, bool first = true, const std::string& fixed_name = "") -> std::string {
  std::string result;
  std::string buffer;

  // Repeated item tags can exhaust a small buffer before the first few values.
  constexpr auto initial_capacity = [] consteval {
    using S = std::conditional_t<std::is_void_v<Schema>, T, Schema>;
    for (const auto& field : get_members<std::meta::dealias(^^S), T>().second)
      if (!field.second.is_no_iter) return 4096;
    return 128;
  }();
  result.reserve(initial_capacity);

  to_xml<Schema>(value, result, buffer, first, fixed_name);

  return result;
}
}  // namespace serial_xml
