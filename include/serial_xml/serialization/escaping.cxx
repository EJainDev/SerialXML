module;
#include <simd>

export module serial_xml:escaping;

import std;
import :validation;

namespace serial_xml {
thread_local std::vector<std::uint64_t> escape_flags;

auto get_escape_bitmask(std::string_view input, bool attribute = false) -> std::size_t {
  using simd_t = std::simd::vec<char>;
  const auto blocks = (input.size() + 63) / 64;
  escape_flags.assign(blocks, 0);
  static constexpr auto indices = std::make_index_sequence<simd_t::size()>{};
  for (std::size_t offset = 0; offset < input.size(); offset += simd_t::size()) {
    const auto count = std::min(static_cast<std::size_t>(simd_t::size()), input.size() - offset);
    auto value = std::simd::partial_load<simd_t>(input.data() + offset, count);
    auto mask = (value == '<') | (value == '>') | (value == '&') | (value == '"') | (value == '\'');
    template for (constexpr auto i : indices) {
      if (i < count && mask[static_cast<int>(i)]) {
        const auto index = offset + i;
        escape_flags[index / 64] |= std::uint64_t{1} << (index % 64);
      }
    }
  }
  // Keep normalization-sensitive whitespace out of the partial SIMD mask.
  detail::validate_xml_text(input, [&](std::size_t index, std::uint32_t c) {
    if (c == 13 || attribute) escape_flags[index / 64] |= std::uint64_t{1} << (index % 64);
  });
  return blocks;
}

auto count_escapes(std::size_t blocks) -> std::size_t {
  std::size_t count = 0;
  for (std::size_t i = 0; i < blocks; ++i) count += std::popcount(escape_flags[i]);
  return count;
}

auto copy_with_escapes(char* buffer, std::string_view input, std::size_t blocks) -> std::size_t {
  char* original = buffer;
  for (std::size_t block = 0; block < blocks; ++block) {
    const auto offset = block * 64;
    const auto count = std::min(64uz, input.size() - offset);
    auto mask = escape_flags[block];
    std::size_t previous = 0;
    while (mask) {
      const auto index = static_cast<std::size_t>(std::countr_zero(mask));
      std::memcpy(buffer, input.data() + offset + previous, index - previous);
      buffer += index - previous;
      std::string_view entity;
      switch (input[offset + index]) {
        case '<':
          entity = "&lt;";
          break;
        case '>':
          entity = "&gt;";
          break;
        case '&':
          entity = "&amp;";
          break;
        case '"':
          entity = "&quot;";
          break;
        case '\'':
          entity = "&apos;";
          break;
        case '\r':
          entity = "&#13;";
          break;
        case '\n':
          entity = "&#10;";
          break;
        case '\t':
          entity = "&#9;";
          break;
        default:
          std::unreachable();
      }
      std::memcpy(buffer, entity.data(), entity.size());
      buffer += entity.size();
      previous = index + 1;
      mask &= mask - 1;
    }
    std::memcpy(buffer, input.data() + offset + previous, count - previous);
    buffer += count - previous;
  }
  return static_cast<std::size_t>(buffer - original);
}
}  // namespace serial_xml
