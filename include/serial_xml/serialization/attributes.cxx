module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:attributes;

import std;
import :annotations;
import :formatting;
import :validation;
import :reflection;
import :metadata;
import :escaping;

namespace serial_xml {
template <auto name>
consteval auto get_attribute_prefix() {
  std::string prefix;
  prefix.reserve(64);

  prefix += ' ';
  prefix += name;
  prefix += "=\"";

  return std::make_tuple(std::define_static_string(prefix), prefix.size());
}

template <auto formatter, class T>
std::string_view formatted_text(std::string& buffer, const T& value) {
  if constexpr (formatter.is_empty() && std::same_as<T, std::string>) {
    return value;
  } else {
    buffer = format_value<formatter>(value);
    return buffer;
  }
}

template <char const* name, auto formatter>
void add_attribute(std::string& result, std::string& buffer, const auto& value) {
  using T = std::decay_t<decltype(value)>;
  static constexpr auto m_t = ^^std::decay_t<decltype(value)>;

  static constexpr auto prefix_result = get_attribute_prefix<name>();
  static constexpr auto prefix = std::get<0>(prefix_result);
  static constexpr auto prefix_size = std::get<1>(prefix_result);
  if constexpr (formatter.is_empty() && std::is_arithmetic_v<T> && sizeof(T) <= 64) {
    if constexpr (std::is_floating_point_v<T>) {
      constexpr auto float_size = std::numeric_limits<T>::max_digits10 + 10;
      static constexpr auto format_resize = float_size + prefix_size + 1;

      const auto original_size = result.size();

      result.resize_and_overwrite(result.size() + format_resize,
                                  [&](char* buf, std::size_t max_size) {
                                    buf += original_size;

                                    std::memcpy(buf, prefix, prefix_size);

                                    buf += prefix_size;

                                    auto [ptr, _] = std::to_chars(buf, buf + float_size, value);

                                    *ptr = '"';

                                    return original_size + prefix_size + ((ptr + 1) - buf);
                                  });
    } else if constexpr (std::is_integral_v<T>) {
      static constexpr auto format_resize = 20 + prefix_size + 1;

      const auto original_size = result.size();

      result.resize_and_overwrite(result.size() + format_resize, [&](char* buf, std::size_t) {
        buf += original_size;

        std::memcpy(buf, prefix, prefix_size);

        buf += prefix_size;

        auto [ptr, _] = std::to_chars(buf, buf + 20, +value);

        *ptr = '"';

        return original_size + prefix_size + ((ptr + 1) - buf);
      });
    }
  } else {
    const auto text = formatted_text<formatter>(buffer, value);
    result.append(prefix, prefix_size);
    detail::append_escaped(result, text, true);
    result.push_back('"');
  }
}

template <auto name>
consteval auto get_tags() {
  std::string opening_tag;
  opening_tag.reserve(std::string_view(name).size() + 2);
  opening_tag += '<';
  opening_tag += name;
  opening_tag += '>';
  std::string closing_tag;
  closing_tag.reserve(std::string_view(name).size() + 3);
  closing_tag += "</";
  closing_tag += name;
  closing_tag += '>';

  return std::tuple{std::define_static_string(opening_tag), opening_tag.size(),
                    std::define_static_string(closing_tag), closing_tag.size()};
}

template <char const* name, bool is_cdata, auto formatter>
void add_child(std::string& result, std::string& buffer, const auto& value) {
  using T = typename std::decay_t<decltype(value)>;
  static constexpr auto m_t = ^^T;

  static constexpr auto tags = get_tags<name>();
  static constexpr auto opening_tag = std::get<0>(tags);
  static constexpr auto opening_tag_size = std::get<1>(tags);
  static constexpr auto closing_tag = std::get<2>(tags);
  static constexpr auto closing_tag_size = std::get<3>(tags);
  static constexpr auto combined_size = opening_tag_size + closing_tag_size;

  const auto original_size = result.size();

  if constexpr (formatter.is_empty() && std::is_arithmetic_v<T> && sizeof(T) <= 64) {
    if constexpr (std::is_floating_point_v<T>) {
      constexpr auto float_size = std::numeric_limits<T>::max_digits10 + 10;
      static constexpr auto format_resize = float_size + combined_size;
      result.resize_and_overwrite(original_size + format_resize,
                                  [&](char* buf, std::size_t max_size) {
                                    buf += original_size;

                                    std::memcpy(buf, opening_tag, opening_tag_size);

                                    buf += opening_tag_size;

                                    auto [ptr, _] = std::to_chars(buf, buf + float_size, value);

                                    std::memcpy(ptr, closing_tag, closing_tag_size);

                                    return original_size + (combined_size + (ptr - buf));
                                  });
    } else if constexpr (std::is_integral_v<T>) {
      static constexpr auto format_resize = 20 + combined_size;

      result.resize_and_overwrite(original_size + format_resize, [&](char* buf, std::size_t) {
        buf += original_size;

        std::memcpy(buf, opening_tag, opening_tag_size);

        buf += opening_tag_size;

        auto [ptr, _] = std::to_chars(buf, buf + 20, +value);

        std::memcpy(ptr, closing_tag, closing_tag_size);

        return original_size + (combined_size + (ptr - buf));
      });
    }
  } else if constexpr (is_cdata) {
    buffer = format_value<formatter>(value);
    detail::validate_xml_text(buffer);
    result += "<![CDATA[";
    for (std::size_t i = 0; i < buffer.size();) {
      if (std::string_view(buffer).substr(i).starts_with("]]>")) {
        result += "]]]]><![CDATA[>";
        i += 3;
      } else if (buffer[i] == '\r') {
        result += "]]>&#13;<![CDATA[";
        ++i;
      } else {
        result += buffer[i++];
      }
    }
    result += "]]>";
  } else {
    const auto text = formatted_text<formatter>(buffer, value);
    result.append(opening_tag, opening_tag_size);
    detail::append_escaped(result, text);
    result.append(closing_tag, closing_tag_size);
  }
}
}  // namespace serial_xml
