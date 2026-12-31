#pragma once
#include "value.h"
#include <cmath>
#include <cstdint>
#include <locale>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

constexpr int kFlexMaxDepth = 256;

struct FlexMap {
  std::vector<std::string> keys;
  std::unordered_map<std::string, Value> items;

  void set(const std::string &key, Value v) {
    auto it = items.find(key);
    if (it == items.end()) {
      keys.push_back(key);
      items.emplace(key, std::move(v));
    } else {
      it->second = std::move(v);
    }
  }
};

inline Value flexWrap(std::shared_ptr<FlexMap> map);

inline std::shared_ptr<FlexMap> flexUnwrap(const Value &v) {
  auto *native = std::get_if<std::shared_ptr<NinNative>>(&v);
  if (!native || (*native)->typeName != "flexrray")
    return nullptr;
  return std::static_pointer_cast<FlexMap>((*native)->data);
}

inline void flexCheckDepth(int depth) {
  if (depth > kFlexMaxDepth)
    throw std::runtime_error(
        "flexrray: data is nested too deeply or contains itself."); // insert spooder maam finger pointing meme
}

inline bool flexValidUtf8(const std::string &s) {
  size_t i = 0;
  while (i < s.size()) {
    unsigned char c = s[i];
    int extra;
    uint32_t cp, min;
    if (c < 0x80) {
      i++;
      continue;
    } else if ((c & 0xE0) == 0xC0) {
      extra = 1;
      cp = c & 0x1F;
      min = 0x80;
    } else if ((c & 0xF0) == 0xE0) {
      extra = 2;
      cp = c & 0x0F;
      min = 0x800;
    } else if ((c & 0xF8) == 0xF0) {
      extra = 3;
      cp = c & 0x07;
      min = 0x10000;
    } else {
      return false;
    }
    if (i + extra >= s.size())
      return false;
    for (int k = 1; k <= extra; k++) {
      unsigned char n = s[i + k];
      if ((n & 0xC0) != 0x80)
        return false;
      cp = (cp << 6) | (n & 0x3F);
    }
    if (cp < min || cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
      return false;
    i += extra + 1;
  }
  return true;
}

inline void flexAppendUtf8(std::string &out, uint32_t cp) {
  if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF))
    throw std::runtime_error("load(): invalid unicode code point.");
  if (cp < 0x80) {
    out += static_cast<char>(cp);
  } else if (cp < 0x800) {
    out += static_cast<char>(0xC0 | (cp >> 6));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += static_cast<char>(0xE0 | (cp >> 12));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  } else {
    out += static_cast<char>(0xF0 | (cp >> 18));
    out += static_cast<char>(0x80 | ((cp >> 12) & 0x3F));
    out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
    out += static_cast<char>(0x80 | (cp & 0x3F));
  }
}

inline double flexParseNumber(const std::string &text) {
  std::istringstream iss(text);
  iss.imbue(std::locale::classic());
  double d = 0;
  if (!(iss >> d) || iss.peek() != std::char_traits<char>::eof())
    throw std::runtime_error("load(): invalid number '" + text + "'.");
  return d;
}

inline std::string flexFormatNumber(double d) {
  if (!std::isfinite(d))
    throw std::runtime_error("dump(): cannot serialize nan or inf.");
  std::string out;
  for (int precision = 15; precision <= 17; precision++) {
    std::ostringstream oss;
    oss.imbue(std::locale::classic());
    oss.precision(precision);
    oss << d;
    out = oss.str();
    std::istringstream iss(out);
    iss.imbue(std::locale::classic());
    double back = 0;
    if ((iss >> back) && back == d)
      break;
  }
  return out;
}

[[noreturn]] inline void flexUnserializable(const std::string &type) {
  throw std::runtime_error("dump(): cannot serialize a value of type '" + type +
                           "'.");
}
