module;
#ifdef __clang__
#include <meta>
#endif

export module serial_xml:parser;

import std;
import :validation;
import :reflection;
import :errors;
import :nodes;
import :conversion;

namespace serial_xml {
namespace detail {
// An XML 1.0 reader without DTD validation. External entities are unsupported;
// namespace names (including prefixes) are matched literally.
class xml_reader {
 public:
  explicit xml_reader(std::string_view input) : input_(input) {}

  [[gnu::always_inline]] inline bool consume(std::string_view token) {
    if (!input_.substr(position_).starts_with(token)) return false;
    position_ += token.size();
    return true;
  }

  // In-place reads validate the whole document before writing. If the input
  // overlaps any destination storage, let the snapshot reader handle it.
  bool overlaps(const void* first, const void* last) const {
    std::less<const void*> less;
    return less(first, input_.data() + input_.size()) && less(input_.data(), last);
  }

  template <bool Check, class T>
  bool ordered(T& value, std::string_view closing) {
    if constexpr (std::is_integral_v<T> && !std::same_as<T, bool>) {
      // Parse once. Whitespace, references and invalid numbers take the
      // general path, which performs normalization and error reporting.
      auto first = input_.data() + position_;
      T parsed;
      auto [end, error] = std::from_chars(first, input_.data() + input_.size(), parsed);
      if (error != std::errc{}) return false;
      if constexpr (!Check) value = parsed;
      position_ += end - first;
      return consume(closing);
    } else if constexpr (std::same_as<T, std::string>) {
      if constexpr (Check) {
        if (overlaps(value.data(), value.data() + value.size())) return false;
        element_text(nullptr, true);
      } else {
        auto token = element_text(&value);
        if (token.data() != value.data()) value.assign(token);
      }
      return consume(closing);
    } else if constexpr (std::is_arithmetic_v<T>) {
      auto token = element_text();
      if (!consume(closing)) return false;
      auto parsed = from_string<T>(token);
      if constexpr (!Check) value = parsed;
      return true;
    } else if constexpr (direct_vector<T>) {
      using Item = typename T::value_type;
      if constexpr (Check) {
        if constexpr (!std::is_arithmetic_v<Item>) {
          return false;
        } else {
          if (!value.empty() && overlaps(value.data(), value.data() + value.size())) return false;
          Item item{};
          while (consume("<element>")) {
            if (!ordered<true>(item, "</element>")) return false;
          }
          return consume(closing);
        }
      }
      value.clear();
      if constexpr (std::is_arithmetic_v<Item>) {
        // A scalar item occupies at least 20 bytes including its tags.
        // Bound speculative allocation on malformed input.
        auto rest = input_.substr(position_);
        if (!value.capacity() && rest.starts_with("<element>")) {
          // Search for the field name, skipping the common '<' tag prefix.
          auto end = rest.find(closing.substr(2));
          if (end != rest.npos && end >= 2) end -= 2;
          if (end != rest.npos) value.reserve(std::min(end / 20, 4096uz));
        }
      }
      while (consume("<element>")) {
        if (!ordered<false>(value.emplace_back(), "</element>")) return false;
      }
    } else {
      template for (constexpr auto m :
                    std::define_static_array(std::meta::nonstatic_data_members_of(
                        ^^T, std::meta::access_context::unprivileged()))) {
        constexpr auto key = std::meta::identifier_of(m);
        constexpr auto open = std::define_static_string("<" + std::string(key) + ">");
        constexpr auto close = std::define_static_string("</" + std::string(key) + ">");
        if (!consume(open) || !ordered<Check>(value.[:m:], close)) return false;
      }
    }
    return consume(closing);
  }

  template <bool Check = false, class T>
  bool direct(T& result, std::string_view root) {
    if constexpr (Check) {
      if (overlaps(std::addressof(result), std::addressof(result) + 1)) return false;
    }
    consume("<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
    return consume("<") && consume(root) && consume(">") && ordered<Check>(result, "</") &&
           consume(root) && consume(">") && position_ == input_.size();
  }

  template <class T>
  bool records(T& result, std::string_view root) {
    prolog();
    if (!consume("<") || !consume(root) || !record(result, root)) return false;
    miscellaneous();
    return position_ == input_.size();
  }

  xml_node read(xml_arena& arena) {
    resource_ = &arena;
    prolog();
    xml_node root(resource_);
    element(root, 0);
    miscellaneous();
    if (position_ != input_.size()) fail("Trailing content after root element");
    return root;
  }

 private:
  // Small documents allocate their temporary tree entirely on the stack.
  // Large documents transparently spill into the monotonic resource's upstream allocator.
  xml_arena* resource_ = nullptr;
  std::string scratch_;
  std::string_view input_;
  std::size_t position_ = 0;

  void prolog() {
    if (input_.starts_with("\xEF\xBB\xBF")) position_ = 3;
    if (starts("<?xml") && input_.size() > position_ + 5 &&
        trim(input_.substr(position_ + 5, 1)).empty())
      declaration();
    miscellaneous();
  }

  bool attribute_value(std::string& value) {
    auto end = input_.find('"', position_);
    if (end == input_.npos) return false;
    auto raw = input_.substr(position_, end - position_);
    if (raw.contains('<')) return false;
    auto text = decode(raw, true, true, &value);
    if (text.data() != value.data()) value.assign(text);
    position_ = end + 1;
    return true;
  }

  // Join ordinary text and CDATA in document order. Comments, children and
  // other markup leave the cursor short of the closing tag and trigger replay.
  void record_text(std::string& value) {
    if (starts("<")) {
      value.clear();
    } else {
      auto text = element_text(&value);
      if (text.data() != value.data()) value.assign(text);
    }
    while (consume("<![CDATA[")) {
      auto end = input_.find("]]>", position_);
      if (end == input_.npos) fail("Unterminated CDATA");
      value.append(decode(input_.substr(position_, end - position_), false));
      position_ = end + 3;
      if (!starts("<")) value.append(element_text());
    }
  }

  // Count tag initials in a bounded prefix, without comparing entire names.
  // This is only a capacity hint, including for prefixes inside CDATA.
  std::size_t record_count(char initial) const {
    auto rest = input_.substr(position_);
    auto length = std::min(rest.size(), 256uz * 1024);
    std::uint32_t count = 0;
    for (std::size_t i = 1; i < length; ++i) count += (rest[i - 1] == '<') & (rest[i] == initial);
    return std::min<std::size_t>(count, 4096);
  }

  template <class T>
  bool record(T& value, std::string_view tag) {
    static constexpr auto members = std::define_static_array(
        std::meta::nonstatic_data_members_of(^^T, std::meta::access_context::unprivileged()));
    template for (constexpr auto m : members) {
      constexpr auto a = get_annotations<m>();
      if constexpr (a.is_attribute) {
        constexpr auto prefix = std::define_static_string(" " + std::string(a.xml_name) + "=\"");
        if (!consume(prefix) || !attribute_value(value.[:m:])) return false;
      }
    }
    if constexpr (!members.empty() && get_annotations<members.back()>().is_attribute) {
      if (consume("/>")) return true;
    }
    if (!consume(">")) return false;
    template for (constexpr auto m : members) {
      constexpr auto a = get_annotations<m>();
      using V = [:std::meta::type_of(m):];
      if constexpr (direct_vector<V>) {
        constexpr auto prefix = std::define_static_string("<" + std::string(a.iter_names.first));
        auto& items = value.[:m:];
        items.clear();
        whitespace();
        if (starts(prefix)) items.reserve(record_count(prefix[1]));
        while (consume(prefix)) {
          if (!record(items.emplace_back(), a.iter_names.first)) return false;
          whitespace();
        }
      } else if constexpr (a.is_raw) {
        record_text(value.[:m:]);
      } else if constexpr (!a.is_attribute) {
        constexpr auto open = std::define_static_string("<" + std::string(a.xml_name));
        constexpr auto close = std::define_static_string("</" + std::string(a.xml_name) + ">");
        whitespace();
        if (!consume(open)) return false;
        if constexpr (std::same_as<V, std::string>) {
          if (!consume(">")) return false;
          record_text(value.[:m:]);
          if (!consume(close)) return false;
        } else if constexpr (std::same_as<V, int>) {
          if (!consume(">") || !ordered<false>(value.[:m:], close)) return false;
        } else if (!record(value.[:m:], a.xml_name)) {
          return false;
        }
      }
    }
    whitespace();
    return consume("</") && consume(tag) && consume(">");
  }

  [[noreturn]] void fail(std::string_view message) const {
    throw deserialization_error(std::string(message) + " at byte " + std::to_string(position_));
  }
  bool starts(std::string_view value) const { return input_.substr(position_).starts_with(value); }
  [[gnu::always_inline]] inline void whitespace() {
    while (position_ < input_.size() && (input_[position_] == ' ' || input_[position_] == '\t' ||
                                         input_[position_] == '\r' || input_[position_] == '\n'))
      ++position_;
  }
  void expect(std::string_view value) {
    if (!starts(value)) fail("Expected " + std::string(value));
    position_ += value.size();
  }
  static bool valid_character(std::uint32_t c) { return xml_character(c); }
  static bool plain_ascii(std::string_view value, bool entities) {
    constexpr std::uint64_t high_bits = 0x8080808080808080ULL;
    constexpr std::uint64_t spaces = 0x2020202020202020ULL;
    constexpr std::uint64_t ampersands = 0x2626262626262626ULL;
    constexpr std::uint64_t ones = 0x0101010101010101ULL;
    std::size_t offset = 0;
    for (; value.size() - offset >= sizeof(std::uint64_t); offset += sizeof(std::uint64_t)) {
      std::uint64_t bytes;
      std::memcpy(&bytes, value.data() + offset, sizeof(bytes));
      // Any non-ASCII byte or character below space needs the full validator.
      if ((bytes & high_bits) || ((bytes - spaces) & ~bytes & high_bits)) return false;
      if (entities) {
        auto difference = bytes ^ ampersands;
        if ((difference - ones) & ~difference & high_bits) return false;
      }
    }
    for (; offset < value.size(); ++offset) {
      auto c = static_cast<unsigned char>(value[offset]);
      if (c < 0x20 || c >= 0x80 || (entities && c == '&')) return false;
    }
    return true;
  }

  // Consume one reference, including the semicolon.
  std::uint32_t reference(std::string_view value, std::size_t& i) const {
    const auto rest = value.substr(i);
    if (rest.starts_with("&amp;")) {
      i += 5;
      return '&';
    }
    if (rest.starts_with("&lt;")) {
      i += 4;
      return '<';
    }
    if (rest.starts_with("&gt;")) {
      i += 4;
      return '>';
    }
    if (rest.starts_with("&quot;")) {
      i += 6;
      return '"';
    }
    if (rest.starts_with("&apos;")) {
      i += 6;
      return '\'';
    }
    const auto end = value.find(';', i + 1);
    if (end == value.npos) fail("Unterminated entity reference");
    if (!rest.starts_with("&#")) fail("Unknown entity reference");
    const bool hex = rest.starts_with("&#x");
    std::uint32_t codepoint{};
    const auto last = value.data() + end;
    auto [ptr, error] =
        std::from_chars(value.data() + i + (hex ? 3 : 2), last, codepoint, hex ? 16 : 10);
    if (error != std::errc{} || ptr != last) fail("Invalid character reference");
    if (!valid_character(codepoint)) fail("Invalid XML character reference");
    i = end + 1;
    return codepoint;
  }

  static void append_codepoint(std::string& output, std::uint32_t codepoint) {
    if (codepoint < 0x80) {
      output += static_cast<char>(codepoint);
      return;
    }
    unsigned count = codepoint < 0x800 ? 2 : codepoint < 0x10000 ? 3 : 4;
    output += static_cast<char>((count == 2   ? 0xC0
                                 : count == 3 ? 0xE0
                                              : 0xF0) |
                                (codepoint >> (6 * (count - 1))));
    for (unsigned j = count - 1; j > 0; --j)
      output += static_cast<char>(0x80 | ((codepoint >> (6 * (j - 1))) & 0x3F));
  }

  // Keep one copy of the UTF-8 and entity decoder across all token kinds.
#if __has_attribute(noclone)
  [[gnu::noclone]]
#endif
  std::string_view decode(std::string_view value, bool entities = true, bool attribute = false,
                          std::string* destination = nullptr, bool validate_only = false) {
    if (plain_ascii(value, entities)) return value;
    // Borrow unchanged text. Copy complete runs between normalized characters
    // into the destination, or into shared scratch for tree nodes.
    auto& output = destination ? *destination : scratch_;
    std::size_t start = 0;
    for (std::size_t i = 0; i < value.size();) {
      const auto index = i;
      const unsigned char c = value[i];
      std::uint32_t codepoint;
      if (c == '&' && entities) {
        codepoint = reference(value, i);
      } else if (c == '\r' || (attribute && (c == '\n' || c == '\t'))) {
        codepoint = attribute ? ' ' : '\n';
        ++i;
        if (c == '\r' && i < value.size() && value[i] == '\n') ++i;
      } else {
        if (!next_codepoint(value, i, codepoint))
          fail(c < 128 ? "Invalid XML character" : "Invalid UTF-8");
        continue;
      }
      if (validate_only) continue;
      if (start == 0) {
        output.clear();
        // A run of &amp; references decodes to one byte per five input bytes.
        output.reserve(index + (value.size() - index) / 5);
      }
      if (index != start) output.append(value.substr(start, index - start));
      append_codepoint(output, codepoint);
      start = i;
    }
    if (start == 0) return value;
    output.append(value.substr(start));
    if (!resource_) return output;
    auto* data = static_cast<char*>(resource_->allocate(output.size(), alignof(char)));
    std::memcpy(data, output.data(), output.size());
    return {data, output.size()};
  }
  // Keep ASCII scanning in the recursive parser; Unicode validation is a cold call.
  [[gnu::always_inline]] inline std::string_view name() {
    auto begin = position_;
    static constexpr auto classes = [] {
      std::array<unsigned char, 256> result{};
      for (unsigned c = 0; c < result.size(); ++c) {
        bool first =
            (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == ':' || c >= 0x80;
        result[c] =
            (first ? 1 : 0) | ((first || (c >= '0' && c <= '9') || c == '-' || c == '.') ? 2 : 0);
      }
      return result;
    }();
    if (position_ == input_.size() || !(classes[static_cast<unsigned char>(input_[position_])] & 1))
      fail("Invalid XML name");
    bool unicode = static_cast<unsigned char>(input_[position_]) >= 0x80;
    ++position_;
    while (position_ < input_.size()) {
      unsigned char c = input_[position_];
      unicode = unicode || c >= 0x80;
      if (!(classes[c] & 2)) break;
      ++position_;
    }
    auto result = input_.substr(begin, position_ - begin);
    if (!unicode) return result;  // The scanning loop already validated ASCII names.
    validate_unicode_name(result);
    return result;
  }
  void validate_unicode_name(std::string_view result) {
    if (!xml_name(result)) fail("Invalid XML name character or UTF-8");
  }
  void comment() {
    expect("<!--");
    auto end = input_.find("--", position_);
    if (end == std::string_view::npos || input_.substr(end, 3) != "-->")
      fail("Malformed XML comment");
    decode(input_.substr(position_, end - position_), false);
    position_ = end + 3;
  }
  void declaration() {
    expect("<?xml");
    // XML 1.0 permits only version, encoding and standalone, in that order.
    std::array<std::pair<std::string_view, std::string_view>, 3> attributes;
    std::size_t count = 0;
    for (;;) {
      auto before = position_;
      whitespace();
      if (starts("?>")) {
        position_ += 2;
        break;
      }
      if (before == position_) fail("Missing whitespace in XML declaration");
      auto key = name();
      whitespace();
      expect("=");
      whitespace();
      if (position_ == input_.size() || (input_[position_] != '\"' && input_[position_] != '\''))
        fail("Expected quoted XML declaration value");
      char quote = input_[position_++];
      auto end = input_.find(quote, position_);
      if (end == std::string_view::npos) fail("Unterminated XML declaration");
      if (count == attributes.size()) fail("Invalid XML declaration attributes");
      attributes[count++] = {key, input_.substr(position_, end - position_)};
      position_ = end + 1;
    }
    if (count == 0 || attributes[0].first != "version" || attributes[0].second != "1.0")
      fail("XML declaration requires version 1.0");
    std::size_t index = 1;
    if (index < count && attributes[index].first == "encoding") {
      auto encoding = attributes[index++].second;
      if (encoding.size() != 5 || (encoding[0] != 'U' && encoding[0] != 'u') ||
          (encoding[1] != 'T' && encoding[1] != 't') ||
          (encoding[2] != 'F' && encoding[2] != 'f') || encoding.substr(3) != "-8")
        fail("Only UTF-8 XML is supported");
    }
    if (index < count && attributes[index].first == "standalone") {
      auto value = attributes[index++].second;
      if (value != "yes" && value != "no") fail("Invalid standalone declaration");
    }
    if (index != count) fail("Invalid XML declaration attributes");
  }
  void processing_instruction() {
    expect("<?");
    auto target = std::string(name());
    for (char& c : target)
      if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
    if (target == "xml") fail("Reserved processing instruction target");
    auto end = input_.find("?>", position_);
    if (end == std::string_view::npos) fail("Unterminated processing instruction");
    if (position_ != end && trim(input_.substr(position_, 1)).size())
      fail("Invalid processing instruction");
    decode(input_.substr(position_, end - position_), false);
    position_ = end + 2;
  }
  void miscellaneous() {
    for (;;) {
      whitespace();
      if (starts("<!--"))
        comment();
      else if (starts("<?")) {
        processing_instruction();
      } else
        break;
    }
  }
  std::string_view element_text(std::string* destination = nullptr, bool validate_only = false) {
    const auto begin = position_;
    const auto end = input_.find('<', begin);
    if (end == input_.npos) {
      position_ = input_.size();
      fail("Unterminated element text");
    }
    const auto value = input_.substr(begin, end - begin);
    if (const auto bad = value.find("]]>"); bad != value.npos) {
      position_ = begin + bad;
      fail("Unescaped CDATA terminator");
    }
    position_ = end;
    return decode(value, true, false, destination, validate_only);
  }

  // Specializing the recursive parser for each of the first few constant
  // depths duplicates the whole function for negligible savings.
#if __has_attribute(noclone)
  [[gnu::noclone]]
#endif
  void element(xml_node& node, std::size_t depth) {
    if (depth >= 256) fail("XML nesting limit exceeded");
    expect("<");
    node.name = name();
    for (;;) {
      auto before = position_;
      whitespace();
      if (starts("/>")) {
        position_ += 2;
        return;
      }
      if (starts(">")) {
        ++position_;
        break;
      }
      if (before == position_) fail("Missing whitespace before attribute");
      auto key = name();
      for (const auto& existing : node.attributes)
        if (existing.first == key) fail("Duplicate attribute");
      whitespace();
      expect("=");
      whitespace();
      if (position_ == input_.size() || (input_[position_] != '"' && input_[position_] != '\''))
        fail("Expected quoted attribute");
      char quote = input_[position_++];
      auto end = input_.find(quote, position_);
      if (end == std::string_view::npos) fail("Unterminated attribute");
      auto value = input_.substr(position_, end - position_);
      if (value.contains('<')) fail("Unescaped '<' in attribute");
      node.attributes.emplace_back(node.resource, key, decode(value, true, true));
      position_ = end + 1;
    }
    // A plain text leaf needs no markup dispatch or second scan of its closing name.
    if (position_ < input_.size() && input_[position_] != '<') {
      node.text.push_back(node.resource, {element_text(), false});
    }
    for (;;) {
      if (position_ == input_.size()) fail("Unterminated element");
      if (input_[position_] == '<' && position_ + 1 < input_.size() &&
          input_[position_ + 1] == '/') {
        position_ += 2;
        if (!input_.substr(position_).starts_with(node.name)) fail("Mismatched closing tag");
        position_ += node.name.size();
        whitespace();
        expect(">");
        return;
      } else if (input_[position_] == '<' && position_ + 1 < input_.size() &&
                 input_[position_ + 1] == '!') {
        if (starts("<!--")) {
          comment();
          continue;
        }
        if (!starts("<![CDATA[")) fail("DTD and markup declarations are unsupported");
        position_ += 9;
        auto begin = position_;
        auto end = input_.find("]]>", position_);
        if (end == std::string_view::npos) fail("Unterminated CDATA");
        std::string joined;
        bool split = false;
        for (;;) {
          auto section = decode(input_.substr(begin, end - begin), false);
          if (split) joined += section;
          position_ = end + 3;
          bool terminator = section.ends_with("]]") && starts("<![CDATA[>");
          bool carriage_return = starts("&#13;<![CDATA[");
          if (!terminator && !carriage_return) {
            if (split) {
              auto* data = static_cast<char*>(resource_->allocate(joined.size(), alignof(char)));
              std::memcpy(data, joined.data(), joined.size());
              node.text.push_back(node.resource, {{data, joined.size()}, true});
            } else {
              node.text.push_back(node.resource, {section, true});
            }
            break;
          }
          if (!split) joined = section;
          split = true;
          if (carriage_return) {
            joined += '\r';
            position_ += 5;
          }
          position_ += 9;
          begin = position_;
          end = input_.find("]]>", position_);
          if (end == std::string_view::npos) fail("Unterminated CDATA");
        }
      } else if (input_[position_] == '<' && position_ + 1 < input_.size() &&
                 input_[position_ + 1] == '?') {
        processing_instruction();
      } else if (input_[position_] == '<') {
        auto& nested = node.children.emplace_back(resource_, resource_);
        element(nested, depth + 1);
      } else {
        node.text.push_back(node.resource, {element_text(), false});
      }
    }
  }
};
}  // namespace detail
}  // namespace serial_xml
