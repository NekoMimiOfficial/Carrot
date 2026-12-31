#pragma once
#include "utils/ctypeutils.h"
#include "utils/flexdata.h"
#include <cstdio>

inline bool flexIsTagName(const std::string &key, size_t minDollars) {
  size_t n = key.find_first_not_of('$');
  if (n == std::string::npos || n < minDollars)
    return false;
  std::string rest = key.substr(n);
  return rest == "b64" || rest == "byte";
}

inline void flexJsonString(std::string &out, const std::string &s) {
  out += '"';
  for (unsigned char c : s) {
    switch (c) {
    case '"':
      out += "\\\"";
      break;
    case '\\':
      out += "\\\\";
      break;
    case '\b':
      out += "\\b";
      break;
    case '\f':
      out += "\\f";
      break;
    case '\n':
      out += "\\n";
      break;
    case '\r':
      out += "\\r";
      break;
    case '\t':
      out += "\\t";
      break;
    default:
      if (c < 0x20) {
        char buf[8];
        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
        out += buf;
      } else {
        out += static_cast<char>(c);
      }
    }
  }
  out += '"';
}

inline void flexJsonWrite(std::string &out, const Value &v, int depth) {
  flexCheckDepth(depth);
  if (std::holds_alternative<std::monostate>(v)) {
    out += "null";
  } else if (auto *d = std::get_if<double>(&v)) {
    out += flexFormatNumber(*d);
  } else if (auto *b = std::get_if<bool>(&v)) {
    out += *b ? "true" : "false";
  } else if (auto *u = std::get_if<uint8_t>(&v)) {
    out += "{\"$byte\":" + std::to_string(static_cast<int>(*u)) + "}";
  } else if (auto *s = std::get_if<std::string>(&v)) {
    if (flexValidUtf8(*s)) {
      flexJsonString(out, *s);
    } else {
      out += "{\"$b64\":";
      flexJsonString(out, b64Encode(*s));
      out += '}';
    }
  } else if (auto *arr = std::get_if<std::shared_ptr<NinArray>>(&v)) {
    out += '[';
    for (size_t i = 0; i < (*arr)->elements.size(); i++) {
      if (i)
        out += ',';
      flexJsonWrite(out, (*arr)->elements[i], depth + 1);
    }
    out += ']';
  } else if (auto map = flexUnwrap(v)) {
    out += '{';
    for (size_t i = 0; i < map->keys.size(); i++) {
      const std::string &key = map->keys[i];
      if (!flexValidUtf8(key))
        throw std::runtime_error("dump(): keys must be valid UTF-8 for json.");
      if (i)
        out += ',';
      bool escape = map->keys.size() == 1 && flexIsTagName(key, 1);
      flexJsonString(out, escape ? "$" + key : key);
      out += ':';
      flexJsonWrite(out, map->items.at(key), depth + 1);
    }
    out += '}';
  } else {
    flexUnserializable(getType(v));
  }
}

struct FlexJsonParser {
  const std::string &src;
  size_t pos = 0;

  explicit FlexJsonParser(const std::string &s) : src(s) {}

  [[noreturn]] void fail(const std::string &msg) {
    throw std::runtime_error("load(): invalid json at position " +
                             std::to_string(pos) + ": " + msg);
  }

  void space() {
    while (pos < src.size() && (src[pos] == ' ' || src[pos] == '\t' ||
                                src[pos] == '\n' || src[pos] == '\r'))
      pos++;
  }

  bool eat(char c) {
    space();
    if (pos < src.size() && src[pos] == c) {
      pos++;
      return true;
    }
    return false;
  }

  uint32_t hex4() {
    if (pos + 4 > src.size())
      fail("short unicode escape");
    uint32_t v = 0;
    for (int i = 0; i < 4; i++) {
      char c = src[pos++];
      v <<= 4;
      if (c >= '0' && c <= '9')
        v |= c - '0';
      else if (c >= 'a' && c <= 'f')
        v |= c - 'a' + 10;
      else if (c >= 'A' && c <= 'F')
        v |= c - 'A' + 10;
      else
        fail("bad unicode escape");
    }
    return v;
  }

  std::string string() {
    if (!eat('"'))
      fail("expected string");
    std::string out;
    while (true) {
      if (pos >= src.size())
        fail("unterminated string");
      unsigned char c = src[pos++];
      if (c == '"')
        break;
      if (c < 0x20)
        fail("control character in string");
      if (c != '\\') {
        out += static_cast<char>(c);
        continue;
      }
      if (pos >= src.size())
        fail("unterminated escape");
      char e = src[pos++];
      switch (e) {
      case '"':
        out += '"';
        break;
      case '\\':
        out += '\\';
        break;
      case '/':
        out += '/';
        break;
      case 'b':
        out += '\b';
        break;
      case 'f':
        out += '\f';
        break;
      case 'n':
        out += '\n';
        break;
      case 'r':
        out += '\r';
        break;
      case 't':
        out += '\t';
        break;
      case 'u': {
        uint32_t cp = hex4();
        if (cp >= 0xD800 && cp <= 0xDBFF) {
          if (src.compare(pos, 2, "\\u") != 0)
            fail("unpaired surrogate");
          pos += 2;
          uint32_t low = hex4();
          if (low < 0xDC00 || low > 0xDFFF)
            fail("unpaired surrogate");
          cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
        }
        flexAppendUtf8(out, cp);
        break;
      }
      default:
        fail("unknown escape");
      }
    }
    return out;
  }

  bool digit() {
    return pos < src.size() && src[pos] >= '0' && src[pos] <= '9';
  }

  void digits() {
    if (!digit())
      fail("expected digit");
    while (digit())
      pos++;
  }

  Value number() {
    size_t start = pos;
    if (src[pos] == '-')
      pos++;
    if (pos < src.size() && src[pos] == '0')
      pos++;
    else
      digits();
    if (pos < src.size() && src[pos] == '.') {
      pos++;
      digits();
    }
    if (pos < src.size() && (src[pos] == 'e' || src[pos] == 'E')) {
      pos++;
      if (pos < src.size() && (src[pos] == '+' || src[pos] == '-'))
        pos++;
      digits();
    }
    return flexParseNumber(src.substr(start, pos - start));
  }

  Value object(int depth) {
    auto map = std::make_shared<FlexMap>();
    if (!eat('}')) {
      do {
        std::string key = string();
        if (!eat(':'))
          fail("expected ':'");
        map->set(key, value(depth + 1));
      } while (eat(','));
      if (!eat('}'))
        fail("expected '}'");
    }
    if (map->keys.size() == 1) {
      std::string key = map->keys[0];
      Value inner = map->items[key];
      if (key == "$b64") {
        if (auto *s = std::get_if<std::string>(&inner))
          return b64Decode(*s);
      } else if (key == "$byte") {
        if (auto *d = std::get_if<double>(&inner))
          if (*d >= 0 && *d <= 255 && *d == std::floor(*d))
            return static_cast<uint8_t>(*d);
      } else if (flexIsTagName(key, 2)) {
        auto unescaped = std::make_shared<FlexMap>();
        unescaped->set(key.substr(1), inner);
        return flexWrap(unescaped);
      }
    }
    return flexWrap(map);
  }

  Value value(int depth) {
    flexCheckDepth(depth);
    space();
    if (pos >= src.size())
      fail("unexpected end");
    char c = src[pos];
    if (c == '"')
      return string();
    if (c == '-' || (c >= '0' && c <= '9'))
      return number();
    if (eat('{'))
      return object(depth);
    if (eat('[')) {
      auto arr = std::make_shared<NinArray>();
      if (!eat(']')) {
        do {
          arr->elements.push_back(value(depth + 1));
        } while (eat(','));
        if (!eat(']'))
          fail("expected ']'");
      }
      return arr;
    }
    if (src.compare(pos, 4, "true") == 0) {
      pos += 4;
      return true;
    }
    if (src.compare(pos, 5, "false") == 0) {
      pos += 5;
      return false;
    }
    if (src.compare(pos, 4, "null") == 0) {
      pos += 4;
      return std::monostate{};
    }
    fail("unexpected character");
  }
};

inline std::string flexJsonDump(const Value &root) {
  std::string out;
  flexJsonWrite(out, root, 0);
  return out;
}

inline Value flexJsonLoad(const std::string &text) {
  FlexJsonParser parser(text);
  Value result = parser.value(0);
  parser.space();
  if (parser.pos != text.size())
    parser.fail("trailing data");
  return result;
}
