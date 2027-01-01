export module serial_xml:annotations;

import std;
import :validation;

namespace serial_xml {
export template <std::size_t N>
struct name {
  char value[N];

  constexpr name(const char (&str)[N]) {
    if (!detail::xml_name(std::string_view(str, N - 1)))
      throw std::invalid_argument("Invalid XML name annotation");
    for (std::size_t i = 0; i < N; ++i) value[i] = str[i];
  }

  static constexpr bool is_empty() { return N == 1; }
};

struct setter_ {};
export constexpr setter_ setter;

struct optional_ {};
export constexpr optional_ optional;

struct skip_ {};
export constexpr skip_ skip;

struct attribute_ {};
export constexpr attribute_ attribute;

struct no_unpack_ {};
export constexpr no_unpack_ no_unpack;

struct unpack_ {};
export constexpr unpack_ unpack;

struct no_iter_ {};
export constexpr no_iter_ no_iter;

struct raw_ {};
export constexpr raw_ raw;

struct text_content_ {};
export constexpr text_content_ text_content;

struct cdata_ {};
export constexpr cdata_ cdata;

struct exclude_on_empty_ {};
export constexpr exclude_on_empty_ exclude_on_empty;

export template <std::size_t N1 = 1, std::size_t N2 = 1>
struct iter {
  char single[N1] = "";
  char multiple[N2] = "";

  constexpr iter(const char (&s)[N1]) {
    if (N1 > 1 && !detail::xml_name(std::string_view(s, N1 - 1)))
      throw std::invalid_argument("Invalid XML iteration name");
    for (std::size_t i = 0; i < N1; ++i) single[i] = s[i];
  }
  constexpr iter(const char (&s)[N1], const char (&m)[N2]) {
    if ((N1 > 1 && !detail::xml_name(std::string_view(s, N1 - 1))) ||
        (N2 > 1 && !detail::xml_name(std::string_view(m, N2 - 1))))
      throw std::invalid_argument("Invalid XML iteration name");
    for (std::size_t i = 0; i < N1; ++i) single[i] = s[i];
    for (std::size_t i = 0; i < N2; ++i) multiple[i] = m[i];
  }
};
}  // namespace serial_xml
