module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:formatting;

import std;
import :annotations;

namespace serial_xml {
export template <std::size_t N = 1, typename F = std::nullptr_t>
struct format {
  char value[N]{};
  F function{};

  constexpr format(const char (&str)[N])
    requires std::same_as<F, std::nullptr_t>
  {
    for (std::size_t i = 0; i < N; ++i) value[i] = str[i];
  }

  constexpr format(F formatter)
    requires(!std::same_as<F, std::nullptr_t>)
      : function(formatter) {}
};

template <std::size_t N>
format(const char (&)[N]) -> format<N>;

template <typename F>
format(F) -> format<1, F>;

template <std::size_t N, typename F>
struct format_config {
  serial_xml::format<N, F> value;

  constexpr bool is_empty() const {
    if constexpr (std::same_as<F, std::nullptr_t>) {
      return value.value[0] == '\0';
    }
    return false;
  }
};

template <auto formatter>
std::string format_value(const auto& input) {
  if constexpr (std::same_as<decltype(formatter.value.function), std::nullptr_t>) {
    std::string result;
    if constexpr (formatter.is_empty()) {
      std::format_to(std::back_inserter(result), "{}", input);
    } else {
      static constexpr auto format_string =
          std::define_static_string(std::string("{:") + formatter.value.value + '}');
      std::vformat_to(std::back_inserter(result), format_string, std::make_format_args(input));
    }
    return result;
  } else {
    return std::string(std::invoke(formatter.value.function, input));
  }
}

template <std::meta::info m>
consteval bool has_format() {
  static constexpr auto annotations = std::define_static_array(std::meta::annotations_of(m));

  template for (constexpr auto a : annotations) {
    static constexpr auto a_t = std::meta::type_of(a);
    if constexpr (std::meta::has_template_arguments(a_t) &&
                  std::meta::template_of(a_t) == ^^::serial_xml::format) {
      return true;
    }
  }
  return false;
}

template <std::meta::info m>
consteval auto get_defined_format() {
  static constexpr auto annotations = std::define_static_array(std::meta::annotations_of(m));

  template for (constexpr auto a : annotations) {
    static constexpr auto a_t = std::meta::type_of(a);
    if constexpr (std::meta::has_template_arguments(a_t) &&
                  std::meta::template_of(a_t) == ^^::serial_xml::format) {
      static constexpr auto value = std::meta::extract<typename[:a_t:]>(a);
      return format_config{value};
    }
  }

  std::unreachable();
}

template <std::meta::info m>
consteval auto get_format() {
  if constexpr (has_format<m>()) {
    return get_defined_format<m>();
  } else {
    return format_config{serial_xml::format{""}};
  }
}
}  // namespace serial_xml
