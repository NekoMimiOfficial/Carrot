#pragma once
#include "utils/ctypeutils.h"
#include "utils/flexdata.h"
#include <utility>

inline bool flexXmlSafe(const std::string &s) {
  for (unsigned char c : s)
    if (c < 0x20 && c != '\t' && c != '\n' && c != '\r')
      return false;
  return flexValidUtf8(s) && s.find("\xEF\xBF\xBE") == std::string::npos &&
         s.find("\xEF\xBF\xBF") == std::string::npos;
}

inline std::string flexXmlEscape(const std::string &s, bool attribute) {
  std::string out;
  for (char c : s) {
    if (c == '&')
      out += "&amp;";
    else if (c == '<')
      out += "&lt;";
    else if (c == '>')
      out += "&gt;";
    else if (c == '"')
      out += "&quot;";
    else if (c == '\r')
      out += "&#13;";
    else if (attribute && c == '\n')
      out += "&#10;";
    else if (attribute && c == '\t')
      out += "&#9;";
    else
      out += c;
  }
  return out;
}

inline void flexXmlWrite(std::string &out, const Value &v,
                         const std::string &tag, const std::string &attrs,
                         int depth) {
  flexCheckDepth(depth);
  std::string type, body;
  if (std::holds_alternative<std::monostate>(v)) {
    type = "nil";
  } else if (auto *d = std::get_if<double>(&v)) {
    type = "number";
    body = flexFormatNumber(*d);
  } else if (auto *b = std::get_if<bool>(&v)) {
    type = "bool";
    body = *b ? "true" : "false";
  } else if (auto *u = std::get_if<uint8_t>(&v)) {
    type = "byte";
    body = std::to_string(static_cast<int>(*u));
  } else if (auto *s = std::get_if<std::string>(&v)) {
    bool safe = flexXmlSafe(*s);
    type = safe ? "string" : "b64";
    body = safe ? flexXmlEscape(*s, false) : b64Encode(*s);
  } else if (auto *arr = std::get_if<std::shared_ptr<NinArray>>(&v)) {
    type = "array";
    for (const auto &element : (*arr)->elements)
      flexXmlWrite(body, element, "item", "", depth + 1);
  } else if (auto map = flexUnwrap(v)) {
    type = "map";
    for (const auto &key : map->keys) {
      std::string keyAttr = flexXmlSafe(key)
                                ? " key=\"" + flexXmlEscape(key, true) + "\""
                                : " keyb64=\"" + b64Encode(key) + "\"";
      flexXmlWrite(body, map->items.at(key), "item", keyAttr, depth + 1);
    }
  } else {
    flexUnserializable(getType(v));
  }
  if (tag == "flexrray")
    out += "<flexrray>" + body + "</flexrray>";
  else
    out +=
        "<" + tag + attrs + " type=\"" + type + "\">" + body + "</" + tag + ">";
}

struct FlexXmlNode {
  std::string name;
  std::unordered_map<std::string, std::string> attrs;
  std::vector<FlexXmlNode> children;
  std::string text;
};

struct FlexXmlParser {
  const std::string &src;
  size_t pos = 0;

  explicit FlexXmlParser(const std::string &s) : src(s) {}

  [[noreturn]] void fail(const std::string &msg) {
    throw std::runtime_error("load(): invalid xml at position " +
                             std::to_string(pos) + ": " + msg);
  }

  bool starts(const char *prefix) {
    return src.compare(pos, std::char_traits<char>::length(prefix), prefix) ==
           0;
  }

  std::string until(const std::string &end) {
    size_t found = src.find(end, pos);
    if (found == std::string::npos)
      fail("expected '" + end + "'");
    std::string out = src.substr(pos, found - pos);
    pos = found + end.size();
    return out;
  }

  bool isSpace() {
    return pos < src.size() && (src[pos] == ' ' || src[pos] == '\t' ||
                                src[pos] == '\n' || src[pos] == '\r');
  }

  void space() {
    while (isSpace())
      pos++;
  }

  void misc() {
    while (true) {
      space();
      if (starts("<!--"))
        until("-->");
      else if (starts("<?"))
        until("?>");
      else
        return;
    }
  }

  std::string name() {
    size_t start = pos;
    while (pos < src.size() && !isSpace() && src[pos] != '>' &&
           src[pos] != '/' && src[pos] != '=' && src[pos] != '<')
      pos++;
    if (start == pos)
      fail("expected name");
    return src.substr(start, pos - start);
  }

  std::string decode(const std::string &raw) {
    std::string out;
    for (size_t i = 0; i < raw.size(); i++) {
      if (raw[i] != '&') {
        out += raw[i];
        continue;
      }
      size_t end = raw.find(';', i);
      if (end == std::string::npos)
        fail("unterminated entity");
      std::string ent = raw.substr(i + 1, end - i - 1);
      i = end;
      if (ent == "amp")
        out += '&';
      else if (ent == "lt")
        out += '<';
      else if (ent == "gt")
        out += '>';
      else if (ent == "quot")
        out += '"';
      else if (ent == "apos")
        out += '\'';
      else if (ent.size() > 1 && ent[0] == '#') {
        bool hex = ent[1] == 'x';
        std::string num = ent.substr(hex ? 2 : 1);
        const char *allowed = hex ? "0123456789abcdefABCDEF" : "0123456789";
        if (num.empty() || num.size() > 7 ||
            num.find_first_not_of(allowed) != std::string::npos)
          fail("bad character reference");
        flexAppendUtf8(out, static_cast<uint32_t>(
                                std::stoul(num, nullptr, hex ? 16 : 10)));
      } else {
        fail("unknown entity");
      }
    }
    return out;
  }

  FlexXmlNode element(int depth) {
    flexCheckDepth(depth);
    if (!starts("<"))
      fail("expected element");
    pos++;
    FlexXmlNode node;
    node.name = name();
    while (true) {
      space();
      if (starts("/>")) {
        pos += 2;
        return node;
      }
      if (starts(">")) {
        pos++;
        break;
      }
      std::string attr = name();
      space();
      if (!starts("="))
        fail("expected '='");
      pos++;
      space();
      if (!starts("\"") && !starts("'"))
        fail("expected quoted attribute");
      std::string quote(1, src[pos++]);
      node.attrs[attr] = decode(until(quote));
    }
    while (true) {
      if (pos >= src.size())
        fail("unclosed element");
      if (starts("<!--")) {
        until("-->");
      } else if (starts("<![CDATA[")) {
        pos += 9;
        node.text += until("]]>");
      } else if (starts("</")) {
        pos += 2;
        if (name() != node.name)
          fail("mismatched closing tag");
        space();
        if (!starts(">"))
          fail("expected '>'");
        pos++;
        return node;
      } else if (starts("<")) {
        node.children.push_back(element(depth + 1));
      } else {
        size_t end = src.find('<', pos);
        if (end == std::string::npos)
          fail("unclosed element");
        node.text += decode(src.substr(pos, end - pos));
        pos = end;
      }
    }
  }
};

inline Value flexXmlValue(const FlexXmlNode &node, const std::string &type,
                          int depth) {
  flexCheckDepth(depth);
  if (type == "map") {
    auto map = std::make_shared<FlexMap>();
    for (const auto &child : node.children) {
      auto t = child.attrs.find("type");
      auto k = child.attrs.find("key");
      auto k64 = child.attrs.find("keyb64");
      if (t == child.attrs.end() ||
          (k == child.attrs.end() && k64 == child.attrs.end()))
        throw std::runtime_error("load(): xml map items need key and type.");
      map->set(k != child.attrs.end() ? k->second : b64Decode(k64->second),
               flexXmlValue(child, t->second, depth + 1));
    }
    return flexWrap(map);
  }
  if (type == "array") {
    auto arr = std::make_shared<NinArray>();
    for (const auto &child : node.children) {
      auto t = child.attrs.find("type");
      if (t == child.attrs.end())
        throw std::runtime_error("load(): xml array items need a type.");
      arr->elements.push_back(flexXmlValue(child, t->second, depth + 1));
    }
    return arr;
  }
  if (!node.children.empty())
    throw std::runtime_error("load(): xml '" + type +
                             "' item cannot have children.");
  if (type == "nil")
    return std::monostate{};
  if (type == "string")
    return node.text;
  if (type == "b64")
    return b64Decode(node.text);
  if (type == "bool" && (node.text == "true" || node.text == "false"))
    return node.text == "true";
  if (type == "number")
    return flexParseNumber(node.text);
  if (type == "byte") {
    double d = flexParseNumber(node.text);
    if (d >= 0 && d <= 255 && d == std::floor(d))
      return static_cast<uint8_t>(d);
  }
  throw std::runtime_error("load(): invalid xml value of type '" + type + "'.");
}

inline std::string flexXmlDump(const Value &root) {
  std::string out;
  flexXmlWrite(out, root, "flexrray", "", 0);
  return out;
}

inline Value flexXmlLoad(const std::string &text) {
  FlexXmlParser parser(text);
  if (parser.starts("\xEF\xBB\xBF"))
    parser.pos = 3;
  parser.misc();
  FlexXmlNode root = parser.element(0);
  parser.misc();
  if (parser.pos != text.size())
    parser.fail("trailing data");
  if (root.name != "flexrray")
    throw std::runtime_error("load(): xml root must be <flexrray>.");
  return flexXmlValue(root, "map", 0);
}
