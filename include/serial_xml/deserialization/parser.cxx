export module serial_xml:parser;

import std;
import :validation;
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

  bool consume(std::string_view token) {
    if (!input_.substr(position_).starts_with(token)) return false;
    position_ += token.size();
    return true;
  }

  template <class T>
  bool ordered(T& value, std::string_view closing) {
    if constexpr (std::is_arithmetic_v<T> || std::same_as<T, std::string>) {
      auto token = element_text();
      if (!consume(closing)) return false;
      value = from_string<T>(token);
      return true;
    } else if constexpr (direct_vector<T>) {
      value.clear();
      while (consume("<element>")) {
        if (!ordered(value.emplace_back(), "</element>")) return false;
      }
    } else {
      template for (constexpr auto m :
                    std::define_static_array(std::meta::nonstatic_data_members_of(
                        ^^T, std::meta::access_context::current()))) {
        constexpr auto key = std::meta::identifier_of(m);
        constexpr auto open = std::define_static_string("<" + std::string(key) + ">");
        constexpr auto close = std::define_static_string("</" + std::string(key) + ">");
        if (!consume(open) || !ordered(value.[:m:], close)) return false;
      }
    }
    return consume(closing);
  }

  template <class T>
  bool direct(T& result, std::string_view root) {
    consume("<?xml version=\"1.0\" encoding=\"UTF-8\"?>");
    return consume("<") && consume(root) && consume(">") && ordered(result, "</") &&
           consume(root) && consume(">") && position_ == input_.size();
  }

  inline xml_node read() {
    if (input_.starts_with("\xEF\xBB\xBF")) position_ = 3;
    whitespace();
    if (starts("<?xml") && input_.size() > position_ + 5 &&
        trim(input_.substr(position_ + 5, 1)).empty())
      declaration();
    miscellaneous();
    xml_node root(&resource_);
    element(root, 0);
    miscellaneous();
    if (position_ != input_.size()) fail("Trailing content after root element");
    return root;
  }

 private:
  // Small documents allocate their temporary tree entirely on the stack.
  // Large documents transparently spill into the monotonic resource's upstream allocator.
  xml_arena resource_;
  std::string_view input_;
  std::size_t position_ = 0;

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

  std::string_view decode(std::string_view value, bool entities = true, bool attribute = false) {
    if (plain_ascii(value, entities)) return value;
    std::pmr::string output(&resource_);
    bool changed = false;
    auto begin_output = [&](std::size_t index) {
      if (!changed) {
        output.assign(value.substr(0, index));
        changed = true;
      }
    };
    for (std::size_t i = 0; i < value.size(); ++i) {
      unsigned char c = value[i];
      if (c == '&' && entities) {
        begin_output(i);
        auto end = value.find(';', i + 1);
        if (end == std::string_view::npos) fail("Unterminated entity reference");
        auto entity = value.substr(i + 1, end - i - 1);
        if (entity == "amp")
          output += '&';
        else if (entity == "lt")
          output += '<';
        else if (entity == "gt")
          output += '>';
        else if (entity == "quot")
          output += '\"';
        else if (entity == "apos")
          output += '\'';
        else if (entity.starts_with('#')) {
          entity.remove_prefix(1);
          int base = 10;
          if (entity.starts_with('x')) {
            base = 16;
            entity.remove_prefix(1);
          }
          std::uint32_t codepoint{};
          auto [ptr, error] =
              std::from_chars(entity.data(), entity.data() + entity.size(), codepoint, base);
          if (entity.empty() || error != std::errc{} || ptr != entity.data() + entity.size())
            fail("Invalid character reference");
          if (!valid_character(codepoint)) fail("Invalid XML character reference");
          // Encoded references need at most four UTF-8 bytes.
          if (codepoint < 0x80)
            output += static_cast<char>(codepoint);
          else {
            unsigned count = codepoint < 0x800 ? 2 : codepoint < 0x10000 ? 3 : 4;
            output += static_cast<char>((count == 2   ? 0xC0
                                         : count == 3 ? 0xE0
                                                      : 0xF0) |
                                        (codepoint >> (6 * (count - 1))));
            for (unsigned j = count - 1; j > 0; --j)
              output += static_cast<char>(0x80 | ((codepoint >> (6 * (j - 1))) & 0x3F));
          }
        } else
          fail("Unknown entity reference");
        i = end;
      } else if (c < 0x80) {
        if (!valid_character(c)) fail("Invalid XML character");
        if (c == '\r' || (attribute && (c == '\n' || c == '\t'))) {
          begin_output(i);
          output += attribute ? ' ' : '\n';
          if (c == '\r' && i + 1 < value.size() && value[i + 1] == '\n') ++i;
        } else if (changed)
          output += static_cast<char>(c);
      } else {
        unsigned length = c >= 0xC2 && c <= 0xDF   ? 2
                          : c >= 0xE0 && c <= 0xEF ? 3
                          : c >= 0xF0 && c <= 0xF4 ? 4
                                                   : 0;
        if (!length || i + length > value.size()) fail("Invalid UTF-8");
        std::uint32_t codepoint = c & (0x7F >> length);
        for (unsigned j = 1; j < length; ++j) {
          auto next = static_cast<unsigned char>(value[i + j]);
          if ((next & 0xC0) != 0x80) fail("Invalid UTF-8");
          codepoint = (codepoint << 6) | (next & 0x3F);
        }
        if ((length == 2 && codepoint < 0x80) || (length == 3 && codepoint < 0x800) ||
            (length == 4 && codepoint < 0x10000) || !valid_character(codepoint))
          fail("Invalid UTF-8");
        if (changed) output.append(value.substr(i, length));
        i += length - 1;
      }
    }
    if (!changed) return value;
    auto* data = static_cast<char*>(resource_.allocate(output.size(), alignof(char)));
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
    std::vector<std::pair<std::string, std::string>> attributes;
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
      attributes.emplace_back(std::move(key), input_.substr(position_, end - position_));
      position_ = end + 1;
    }
    if (attributes.empty() || attributes[0].first != "version" || attributes[0].second != "1.0")
      fail("XML declaration requires version 1.0");
    std::size_t index = 1;
    if (index < attributes.size() && attributes[index].first == "encoding") {
      auto encoding = attributes[index++].second;
      for (char& c : encoding)
        if (c >= 'a' && c <= 'z') c = static_cast<char>(c - 'a' + 'A');
      if (encoding != "UTF-8") fail("Only UTF-8 XML is supported");
    }
    if (index < attributes.size() && attributes[index].first == "standalone") {
      auto value = attributes[index++].second;
      if (value != "yes" && value != "no") fail("Invalid standalone declaration");
    }
    if (index != attributes.size()) fail("Invalid XML declaration attributes");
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
  [[gnu::always_inline]] inline std::string_view element_text() {
    auto begin = position_;
    bool plain = true;
    while (position_ < input_.size() && input_[position_] != '<') {
      auto c = static_cast<unsigned char>(input_[position_]);
      plain = plain && c >= 0x20 && c < 0x80 && c != '&';
      if (c == ']' && input_.substr(position_).starts_with("]]>"))
        fail("Unescaped CDATA terminator");
      ++position_;
    }
    if (position_ == input_.size()) fail("Unterminated element text");
    auto value = input_.substr(begin, position_ - begin);
    return plain ? value : decode(value);
  }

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
              auto* data = static_cast<char*>(resource_.allocate(joined.size(), alignof(char)));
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
        auto& nested = node.children.emplace_back(&resource_, &resource_);
        element(nested, depth + 1);
      } else {
        node.text.push_back(node.resource, {element_text(), false});
      }
    }
  }
};
}  // namespace detail
}  // namespace serial_xml
