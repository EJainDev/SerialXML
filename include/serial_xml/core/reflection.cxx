module;
#ifdef __clang__
#include <deque>
#include <forward_list>
#include <meta>
#include <valarray>
#endif

export module serial_xml:reflection;

import std;
import :annotations;
import :formatting;
import :validation;

namespace serial_xml {
template <std::meta::info m>
inline decltype(auto) get_value(auto&& s) {
  return (s.[:m:]);
}

template <std::meta::info m>
  requires(std::meta::is_function(m))
inline decltype(auto) get_value(auto&& s) {
  return s.[:m:]();
}

// GCC retains const on marker annotations while Clang strips it.
consteval bool annotation_is(std::meta::info type, std::meta::info marker) {
  return std::meta::remove_cvref(type) == std::meta::remove_cvref(marker);
}

consteval bool is_annotated_setter(std::meta::info member) {
  if (!std::meta::is_function(member) && !std::meta::is_nonstatic_data_member(member) &&
      !std::meta::is_variable(member))
    return false;
  for (auto annotation : std::meta::annotations_of(member)) {
    if (annotation_is(std::meta::type_of(annotation), ^^decltype(serial_xml::setter))) return true;
  }
  return false;
}

template <std::meta::info m>
struct value_type {
  using t = std::remove_cvref_t<typename[:std::meta::type_of(m):]>;
  static constexpr auto m_t = std::meta::dealias(std::meta::type_of(m));
};

template <std::meta::info m>
  requires(std::meta::is_function(m))
struct value_type<m> {
  static consteval std::meta::info reflected_type() {
    auto parameters = std::meta::parameters_of(m);
    if ((is_annotated_setter(m) || !std::meta::is_const(m)) && parameters.size() == 1) {
      return std::meta::type_of(parameters.front());
    } else {
      return std::meta::return_type_of(m);
    }
  }
  using t = std::remove_cvref_t<typename[:reflected_type():]>;
  static constexpr auto m_t = std::meta::dealias(std::meta::remove_cvref(reflected_type()));
};

template <std::meta::info m>
using value_t = typename value_type<m>::t;

template <std::meta::info m>
constexpr auto value_m_t = value_type<m>::m_t;

consteval bool is_stl_sequence(std::meta::info t) {
  return t == ^^std::vector || t == ^^std::array ||
#if __has_include(<inplace_vector>)
         t == ^^std::inplace_vector ||
#endif
         t == ^^std::deque || t == ^^std::forward_list || t == ^^std::span ||
         t == ^^std::valarray;
}

template <std::meta::info m>
consteval bool is_stl_handled() {
  // Compare template identities directly, including libc++ inline namespaces.
  constexpr auto type = std::meta::dealias(m);
  if constexpr (!std::meta::has_template_arguments(type)) return false;
  return is_stl_sequence(std::meta::template_of(type)) ||
         std::meta::template_of(type) == ^^std::optional;
}

struct member_metadata {
  bool is_attribute, is_cdata, is_no_iter, is_raw, is_skip, is_unpack;
  std::pair<char const*, char const*> iter_names;
  char const* xml_name;
  bool exclude_empty;
};

template <std::meta::info m, std::meta::info source = m>
consteval member_metadata get_annotations() {
  static constexpr auto annotations = std::define_static_array(std::meta::annotations_of(m));

  bool is_attribute = false;
  bool is_cdata = false;
  bool is_no_iter = !is_stl_handled<value_m_t<source>>();
  bool is_raw = false;
  bool text_content = false;
  bool is_skip = false;
  bool is_unpack = std::meta::is_class_type(value_m_t<source>) &&
                   !std::formattable<value_t<source>, char> && !is_stl_handled<value_m_t<source>>();

  bool has_custom_format_function = false;
  std::optional<std::pair<std::string, std::string>> iter_names;

  std::string name;

  bool is_exclude_on_empty = false;

  template for (constexpr auto a : annotations) {
    static constexpr auto a_t = std::meta::type_of(a);
    if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::attribute))) {
      is_attribute = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::cdata))) {
      is_cdata = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::no_iter))) {
      is_no_iter = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::raw))) {
      is_raw = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::text_content))) {
      static_assert(std::same_as<value_t<source>, std::string>,
                    "serial_xml::text_content requires a string");
      text_content = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::skip))) {
      is_skip = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::unpack))) {
      is_unpack = true;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::no_unpack))) {
      is_unpack = false;
    } else if constexpr (annotation_is(a_t, ^^decltype(::serial_xml::exclude_on_empty))) {
      is_exclude_on_empty = true;
    } else if constexpr (std::meta::has_template_arguments(a_t)) {
      if constexpr (std::meta::template_of(a_t) == ^^::serial_xml::format) {
        static constexpr auto format_value = std::meta::extract<typename[:a_t:]>(a);
        if constexpr (!std::same_as<decltype(format_value.function), std::nullptr_t>) {
          has_custom_format_function = true;
        }
      } else if constexpr (std::meta::template_of(a_t) == ^^::serial_xml::iter) {
        if constexpr (!std::ranges::range<value_t<source>>) {
          throw std::logic_error(
              "serial_xml::iter annotation can only be applied to range types. Member name: " +
              std::string(std::meta::identifier_of(m)));
        }

        static constexpr auto iter_value = std::meta::extract<typename[:a_t:]>(a);

        std::string multiple_name;
        std::string single_name;

        if constexpr (sizeof(iter_value.multiple) == 1) {
          if constexpr (std::meta::has_identifier(m)) {
            static constexpr auto temp_name = std::meta::identifier_of(m);
            multiple_name = std::string(temp_name);
          } else {
            multiple_name = "elements";
          }
        } else {
          static constexpr auto temp_name = iter_value.multiple;
          multiple_name = std::string(temp_name);
        }

        if constexpr (sizeof(iter_value.single) == 1) {
          single_name = "element";
        } else {
          static constexpr auto temp_name = iter_value.single;
          single_name = std::string(temp_name);
        }

        iter_names = std::make_pair(std::move(single_name), std::move(multiple_name));
      } else if constexpr (std::meta::template_of(a_t) == ^^::serial_xml::name) {
        static constexpr auto name_value = std::meta::extract<typename[:a_t:]>(a);
        name = std::string(name_value.value);
      }
    }
  }

  if constexpr (std::ranges::range<value_t<source>>) {
    if (iter_names.has_value()) {
      using m_t = std::ranges::range_value_t<value_t<source>>;
      is_unpack = std::is_class_v<m_t> && !std::formattable<m_t, char>;
    }
  }

  if (has_custom_format_function) {
    is_unpack = false;
  }

  if (text_content) {
    if (is_raw || is_cdata || is_attribute || is_unpack || iter_names)
      throw std::invalid_argument("Conflicting serial_xml::text_content annotations");
    is_raw = true;  // Both representations write escaped, unwrapped text.
  }

  if (name.empty()) {
    if constexpr (std::meta::has_identifier(m)) {
      static constexpr auto temp_name = std::meta::identifier_of(m);
      name = std::string(temp_name);
    } else {
      name = "field";
    }
  }

  if (!detail::xml_name(name)) throw std::invalid_argument("Invalid XML member name");

  return {is_attribute,
          is_cdata,
          is_no_iter,
          is_raw,
          is_skip,
          is_unpack,
          (iter_names.has_value()) ? std::make_pair(std::define_static_string(iter_names->first),
                                                    std::define_static_string(iter_names->second))
                                   : std::make_pair<char const*, char const*>(nullptr, nullptr),
          std::define_static_string(name),
          is_exclude_on_empty};
}

consteval bool is_serializable_member(std::meta::info member) {
  if (is_annotated_setter(member)) return false;
  if (std::meta::is_nonstatic_data_member(member) || std::meta::is_variable(member)) {
    return true;
  }
  if (!std::meta::is_function(member) || std::meta::is_constructor(member) ||
      std::meta::is_destructor(member) || std::meta::is_static_member(member) ||
      !std::meta::is_const(member) || std::meta::is_rvalue_reference_qualified(member) ||
      std::meta::return_type_of(member) == ^^void) {
    return false;
  }
  for (auto parameter : std::meta::parameters_of(member)) {
    if (!std::meta::has_default_argument(parameter)) {
      return false;
    }
  }
  return true;
}
}  // namespace serial_xml
