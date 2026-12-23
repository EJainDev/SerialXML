export module serial_xml:prettify;

import std;
import :errors;
import :nodes;
import :parser;
import :conversion;
import :validation;

namespace serial_xml {
// Indent element-only content; text-bearing and xml:space subtrees stay byte-for-byte intact.
export auto prettify(const std::string& xml) -> std::string {
  detail::xml_arena arena;
  detail::xml_reader reader(xml);
  [[maybe_unused]] auto root = reader.read(arena);
  struct token {
    std::size_t begin;
    std::size_t end;
    std::size_t match;
    int depth;
    bool preserve = false;
  };
  std::vector<token> tokens;
  std::vector<std::size_t> stack;
  const std::size_t bom_size = std::string_view(xml).starts_with("\xEF\xBB\xBF") ? 3 : 0;
  for (std::size_t i = bom_size; i < xml.size();) {
    const auto begin = i;
    if (xml[i] != '<') {
      i = xml.find('<', i);
      if (i == std::string::npos) i = xml.size();
      if (!stack.empty()) tokens[stack.back()].preserve = true;
      tokens.push_back({begin, i, tokens.size(), static_cast<int>(stack.size()), true});
      continue;
    }
    const auto rest = std::string_view(xml).substr(i);
    bool special =
        rest.starts_with("<!--") || rest.starts_with("<![CDATA[") || rest.starts_with("<?");
    if (special) {
      auto terminator = rest.starts_with("<!--")        ? "-->"
                        : rest.starts_with("<![CDATA[") ? "]]>"
                                                        : "?>";
      i = xml.find(terminator, i) + std::string_view(terminator).size();
      if (rest.starts_with("<![CDATA[") && !stack.empty()) tokens[stack.back()].preserve = true;
    } else {
      char quote = 0;
      while (++i < xml.size()) {
        if (quote) {
          if (xml[i] == quote) quote = 0;
        } else if (xml[i] == '\'' || xml[i] == '"') {
          quote = xml[i];
        } else if (xml[i] == '>') {
          ++i;
          break;
        }
      }
    }
    const auto tag = std::string_view(xml).substr(begin, i - begin);
    bool closing = tag.starts_with("</");
    bool opening = !special && !closing && !tag.ends_with("/>");
    int depth = static_cast<int>(stack.size());
    if (closing) {
      --depth;
      tokens[stack.back()].match = tokens.size();
      stack.pop_back();
    }
    tokens.push_back({begin, i, tokens.size(), depth, tag.contains("xml:space")});
    if (opening) stack.push_back(tokens.size() - 1);
  }

  std::string result = xml.substr(0, bom_size);
  result.reserve(xml.size());
  for (std::size_t i = 0; i < tokens.size(); ++i) {
    const auto& t = tokens[i];
    if (result.size() > bom_size && result.back() != '\n') result += '\n';
    result.append(static_cast<std::size_t>(t.depth) * 2, ' ');
    const auto end = tokens[t.match].end;
    if (t.preserve && t.match != i) {
      result.append(xml, t.begin, end - t.begin);
      i = t.match;
    } else {
      result.append(xml, t.begin, t.end - t.begin);
    }
  }
  return result;
}
}  // namespace serial_xml
