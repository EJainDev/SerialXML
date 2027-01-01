module;
#if __has_include(<simd>)
#include <simd>
#endif

export module serial_xml:escaping;

import std;
import :validation;

namespace serial_xml {
namespace detail {
constexpr std::string_view entity_for(unsigned char c, bool attribute) {
  if (!attribute && (c == '\n' || c == '\t')) return {};
  switch (c) {
    case '<':
      return "&lt;";
    case '>':
      return "&gt;";
    case '&':
      return "&amp;";
    case '"':
      return "&quot;";
    case '\'':
      return "&apos;";
    case '\r':
      return "&#13;";
    case '\n':
      return "&#10;";
    case '\t':
      return "&#9;";
    default:
      return {};
  }
}

// Skip printable ASCII in whole vectors. Flush contiguous runs only at
// entities, so plain values need one copy and no per-thread mask storage.
void append_escaped(std::string& result, std::string_view input, bool attribute = false) {
  static constexpr auto special_byte = [] {
    std::array<bool, 256> table{};
    for (unsigned i = 0; i < table.size(); ++i)
      table[i] = i < 32 || i >= 128 || !entity_for(i, true).empty();
    return table;
  }();
  std::size_t start = 0;
  for (std::size_t i = 0; i < input.size();) {
#if __has_include(<simd>)
    using bytes = std::simd::vec<char>;
    constexpr std::size_t width = bytes::size();
    if (input.size() - i >= width) {
      auto v = std::simd::partial_load<bytes>(input.data() + i, width);
      auto special = (v < char(32)) | ((v & char(0x80)) != char(0)) | (v == '<') | (v == '>') |
                     (v == '&') | (v == '"') | (v == '\'');
      if (!std::simd::any_of(special)) {
        i += width;
        continue;
      }
    }
    const auto end = std::min(i + width, input.size());
#else
    const auto end = input.size();
#endif
    while (i < end) {
      const auto index = i;
      const auto c = static_cast<unsigned char>(input[i]);
      if (!special_byte[c]) {
        ++i;
        continue;
      }
      if (c < 32 || c >= 128) {
        std::uint32_t codepoint;
        if (!next_codepoint(input, i, codepoint))
          throw std::invalid_argument("Invalid XML character or UTF-8 in serialized value");
      } else {
        ++i;
      }
      if (auto entity = entity_for(c, attribute); !entity.empty()) {
        if (index != start) result.append(input.substr(start, index - start));
        result.append(entity);
        start = i;
      }
    }
  }
  result.append(input.substr(start));
}
}  // namespace detail
}  // namespace serial_xml
