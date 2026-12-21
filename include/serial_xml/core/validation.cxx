export module serial_xml:validation;

import std;

namespace serial_xml {
namespace detail {
constexpr bool xml_character(std::uint32_t c) {
  return c == 9 || c == 10 || c == 13 || (c >= 0x20 && c <= 0xD7FF) ||
         (c >= 0xE000 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0x10FFFF);
}

constexpr bool next_codepoint(std::string_view input, std::size_t& i, std::uint32_t& c) {
  auto first = static_cast<unsigned char>(input[i++]);
  c = first;
  if (first < 0x80) return xml_character(c);
  unsigned length = first >= 0xC2 && first <= 0xDF   ? 2
                    : first >= 0xE0 && first <= 0xEF ? 3
                    : first >= 0xF0 && first <= 0xF4 ? 4
                                                     : 0;
  if (!length || input.size() - i < length - 1) return false;
  c = first & (0x7F >> length);
  for (unsigned j = 1; j < length; ++j) {
    auto next = static_cast<unsigned char>(input[i++]);
    if ((next & 0xC0) != 0x80) return false;
    c = (c << 6) | (next & 0x3F);
  }
  return !(length == 2 && c < 0x80) && !(length == 3 && c < 0x800) &&
         !(length == 4 && c < 0x10000) && xml_character(c);
}

constexpr bool xml_name(std::string_view name) {
  if (name.empty()) return false;
  for (std::size_t i = 0; i < name.size();) {
    bool first = i == 0;
    std::uint32_t c;
    if (!next_codepoint(name, i, c)) return false;
    bool start = c == ':' || c == '_' || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
                 (c >= 0xC0 && c <= 0xD6) || (c >= 0xD8 && c <= 0xF6) ||
                 (c >= 0xF8 && c <= 0x2FF) || (c >= 0x370 && c <= 0x37D) ||
                 (c >= 0x37F && c <= 0x1FFF) || (c >= 0x200C && c <= 0x200D) ||
                 (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF) ||
                 (c >= 0x3001 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFDCF) ||
                 (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
    if (!start && (first || !(c == '-' || c == '.' || (c >= '0' && c <= '9') || c == 0xB7 ||
                              (c >= 0x300 && c <= 0x36F) || (c >= 0x203F && c <= 0x2040))))
      return false;
  }
  return true;
}

template <typename F>
void validate_xml_text(std::string_view input, F on_whitespace) {
  for (std::size_t i = 0; i < input.size();) {
    // Ordinary ASCII needs neither Unicode decoding nor whitespace handling.
    if (input.size() - i >= sizeof(std::uint64_t)) {
      std::uint64_t bytes;
      std::memcpy(&bytes, input.data() + i, sizeof(bytes));
      constexpr auto high_bits = 0x8080808080808080ULL;
      constexpr auto spaces = 0x2020202020202020ULL;
      if (!(bytes & high_bits) && !((bytes - spaces) & ~bytes & high_bits)) {
        i += sizeof(bytes);
        continue;
      }
    }
    const auto index = i;
    std::uint32_t c;
    if (!next_codepoint(input, i, c))
      throw std::invalid_argument("Invalid XML character or UTF-8 in serialized value");
    if (c == 9 || c == 10 || c == 13) on_whitespace(index, c);
  }
}

void validate_xml_text(std::string_view input) {
  validate_xml_text(input, [](std::size_t, std::uint32_t) {});
}
}  // namespace detail
}  // namespace serial_xml
