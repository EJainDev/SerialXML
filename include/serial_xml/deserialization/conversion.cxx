export module serial_xml:conversion;

import std;
import :errors;
import :validation;
import :reflection;

namespace serial_xml {
namespace detail {
template <typename>
inline constexpr bool dependent_false = false;

template <typename T>
struct optional_type : std::false_type {};
template <typename T>
struct optional_type<std::optional<T>> : std::true_type {
  using value_type = T;
};

template <typename T>
struct scalar_type {
  using type = T;
};
template <typename T>
struct scalar_type<std::optional<T>> {
  using type = T;
};

template <typename T>
struct array_type : std::false_type {};
template <typename T, std::size_t N>
struct array_type<std::array<T, N>> : std::true_type {};

template <typename T>
struct valarray_type : std::false_type {};
template <typename T>
struct valarray_type<std::valarray<T>> : std::true_type {};

inline std::string_view trim(std::string_view text) {
  auto whitespace = [](char c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n'; };
  while (!text.empty() && whitespace(text.front())) text.remove_prefix(1);
  while (!text.empty() && whitespace(text.back())) text.remove_suffix(1);
  return text;
}

// std::format's range and tuple syntax, with nested brackets and quoted strings.
std::vector<std::string_view> split_values(std::string_view text, char open, char close) {
  text = trim(text);
  if (text.size() < 2 || text.front() != open || text.back() != close) {
    throw deserialization_error("Expected a bracketed string representation");
  }
  text.remove_prefix(1);
  text.remove_suffix(1);
  std::vector<std::string_view> values;
  if (trim(text).empty()) return values;
  std::vector<char> brackets;
  char quote = 0;
  bool escaped = false;
  std::size_t start = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (quote) {
      if (escaped)
        escaped = false;
      else if (c == '\\')
        escaped = true;
      else if (c == quote)
        quote = 0;
    } else if (c == '"' || c == '\'') {
      quote = c;
    } else if (c == '[' || c == '(' || c == '{') {
      brackets.push_back(c == '[' ? ']' : c == '(' ? ')' : '}');
    } else if (c == ']' || c == ')' || c == '}') {
      if (brackets.empty() || brackets.back() != c) {
        throw deserialization_error("Unbalanced string representation");
      }
      brackets.pop_back();
    } else if (c == ',' && brackets.empty()) {
      values.push_back(trim(text.substr(start, i - start)));
      start = i + 1;
    }
  }
  if (quote || !brackets.empty()) throw deserialization_error("Unbalanced string representation");
  values.push_back(trim(text.substr(start)));
  for (auto value : values) {
    if (value.empty()) throw deserialization_error("Empty item in string representation");
  }
  return values;
}

void append_codepoint(std::string& output, std::uint32_t c) {
  if (c > 0x10FFFF || (c >= 0xD800 && c <= 0xDFFF))
    throw deserialization_error("Invalid Unicode escape in string representation");
  if (c < 0x80)
    output += static_cast<char>(c);
  else if (c < 0x800) {
    output += static_cast<char>(0xC0 | (c >> 6));
    output += static_cast<char>(0x80 | (c & 0x3F));
  } else if (c < 0x10000) {
    output += static_cast<char>(0xE0 | (c >> 12));
    output += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    output += static_cast<char>(0x80 | (c & 0x3F));
  } else {
    output += static_cast<char>(0xF0 | (c >> 18));
    output += static_cast<char>(0x80 | ((c >> 12) & 0x3F));
    output += static_cast<char>(0x80 | ((c >> 6) & 0x3F));
    output += static_cast<char>(0x80 | (c & 0x3F));
  }
}

std::string unquote(std::string_view text) {
  if (text.size() < 2 || text.front() != '"' || text.back() != '"') return std::string(text);
  std::string result;
  for (std::size_t i = 1; i + 1 < text.size(); ++i) {
    if (text[i] != '\\') {
      if (text[i] == '"') throw deserialization_error("Unescaped quote in string representation");
      result += text[i];
      continue;
    }
    if (++i + 1 >= text.size()) throw deserialization_error("Invalid quoted string escape");
    switch (text[i]) {
      case '\\':
        result += '\\';
        break;
      case '"':
        result += '"';
        break;
      case '\'':
        result += '\'';
        break;
      case 'n':
        result += '\n';
        break;
      case 'r':
        result += '\r';
        break;
      case 't':
        result += '\t';
        break;
      case 'u': {
        if (i + 1 >= text.size() || text[++i] != '{')
          throw deserialization_error("Expected braced Unicode escape");
        auto end = text.find('}', i + 1);
        if (end == std::string_view::npos || end + 1 >= text.size())
          throw deserialization_error("Unterminated Unicode escape");
        auto digits = text.substr(i + 1, end - i - 1);
        std::uint32_t codepoint{};
        auto [ptr, error] =
            std::from_chars(digits.data(), digits.data() + digits.size(), codepoint, 16);
        if (digits.empty() || error != std::errc{} || ptr != digits.data() + digits.size())
          throw deserialization_error("Invalid Unicode escape");
        append_codepoint(result, codepoint);
        i = end;
        break;
      }
      default:
        throw deserialization_error("Unsupported quoted string escape");
    }
  }
  return result;
}

template <typename T, typename E>
void append(T& container, E&& item) {
  if constexpr (requires { container.push_back(std::forward<E>(item)); }) {
    container.push_back(std::forward<E>(item));
  } else if constexpr (requires { container.insert(std::forward<E>(item)); }) {
    container.insert(std::forward<E>(item));
  } else {
    static_assert(dependent_false<T>, "Deserialization requires an owning, writable container");
  }
}

template <typename T, typename Parse>
T make_range(std::size_t count, Parse parse) {
  T result{};
  if constexpr (requires { T::capacity(); }) {
    if (count > T::capacity())
      throw deserialization_error("Too many elements for fixed-capacity container");
  }
  if constexpr (requires { result.reserve(count); }) result.reserve(count);
  if constexpr (array_type<T>::value) {
    if (count != result.size()) throw deserialization_error("Wrong number of array elements");
    for (std::size_t i = 0; i < count; ++i) result[i] = parse(i);
  } else if constexpr (valarray_type<T>::value) {
    result.resize(count);
    for (std::size_t i = 0; i < count; ++i) result[i] = parse(i);
  } else if constexpr (requires { result.before_begin(); }) {
    auto tail = result.before_begin();
    for (std::size_t i = 0; i < count; ++i) tail = result.insert_after(tail, parse(i));
  } else {
    for (std::size_t i = 0; i < count; ++i) append(result, parse(i));
  }
  return result;
}
}  // namespace detail

export template <typename T>
T from_string(std::string_view text);

namespace detail {
template <typename T>
T range_item(std::string_view text) {
  if constexpr (std::same_as<T, std::string>) {
    return unquote(text);
  } else if constexpr (std::same_as<T, char>) {
    if (text.size() >= 2 && text.front() == '\'' && text.back() == '\'') {
      auto value = unquote(std::string("\"") + std::string(text.substr(1, text.size() - 2)) + "\"");
      if (value.size() != 1) throw deserialization_error("Expected one character");
      return value.front();
    }
    return from_string<T>(text);
  } else {
    return from_string<T>(text);
  }
}

template <typename T, std::size_t... I>
T make_tuple(const std::vector<std::string_view>& values, std::index_sequence<I...>) {
  return T{range_item<std::remove_cvref_t<std::tuple_element_t<I, T>>>(values[I])...};
}
}  // namespace detail

export template <typename T>
T from_string(std::string_view text) {
  if constexpr (std::same_as<T, std::string>) {
    return std::string(text);
  } else if constexpr (std::same_as<T, bool>) {
    text = detail::trim(text);
    if (text == "true" || text == "1") return true;
    if (text == "false" || text == "0") return false;
    throw deserialization_error("Invalid boolean value");
  } else if constexpr (std::is_arithmetic_v<T>) {
    text = detail::trim(text);
    if (text.empty()) throw deserialization_error("Empty numeric value");
    T value{};
    auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
    if (error != std::errc{} || end != text.data() + text.size() || text.empty()) {
      throw deserialization_error("Invalid or out-of-range numeric value: " + std::string(text));
    }
    return value;
  } else if constexpr (detail::optional_type<T>::value) {
    return T{from_string<typename T::value_type>(text)};
  } else if constexpr (requires { typename std::tuple_size<T>::type; } &&
                       !detail::array_type<T>::value) {
    auto values = detail::split_values(text, '(', ')');
    constexpr auto count = std::tuple_size_v<T>;
    if (values.size() != count) throw deserialization_error("Wrong number of tuple elements");
    return detail::make_tuple<T>(values, std::make_index_sequence<count>{});
  } else if constexpr (requires { typename T::value_type; } &&
                       (std::ranges::range<T> || detail::valarray_type<T>::value)) {
    // Associative maps use {key: value}; sequences use [value, ...].
    if constexpr (requires { typename T::mapped_type; }) {
      auto values = detail::split_values(text, '{', '}');
      T result;
      for (auto entry : values) {
        // Locate the separator outside quoted strings and nested values.
        std::size_t separator = std::string_view::npos;
        char quote = 0;
        int depth = 0;
        bool escape = false;
        for (std::size_t i = 0; i < entry.size(); ++i) {
          char c = entry[i];
          if (quote) {
            if (escape)
              escape = false;
            else if (c == '\\')
              escape = true;
            else if (c == quote)
              quote = 0;
          } else if (c == '"' || c == '\'')
            quote = c;
          else if (c == '[' || c == '(' || c == '{')
            ++depth;
          else if (c == ']' || c == ')' || c == '}')
            --depth;
          else if (c == ':' && depth == 0) {
            separator = i;
            break;
          }
        }
        if (separator == std::string_view::npos)
          throw deserialization_error("Missing map separator");
        result.emplace(
            detail::range_item<typename T::key_type>(detail::trim(entry.substr(0, separator))),
            detail::range_item<typename T::mapped_type>(detail::trim(entry.substr(separator + 1))));
      }
      return result;
    } else {
      constexpr bool is_set = requires { typename T::key_type; };
      auto values = detail::split_values(text, is_set ? '{' : '[', is_set ? '}' : ']');
      return detail::make_range<T>(values.size(), [&](std::size_t i) {
        return detail::range_item<typename T::value_type>(values[i]);
      });
    }
  } else {
    static_assert(detail::dependent_false<T>,
                  "Implement serial_xml::from_string<T>(std::string_view) for this leaf type");
  }
}
}  // namespace serial_xml
