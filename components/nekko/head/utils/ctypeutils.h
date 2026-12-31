#pragma once
#include "value.h"
#include <cstdint>
#include <stdexcept>
#include <string>
#include <variant>

inline std::string getType(Value arg) {
  const Value &v = arg;
  if (std::holds_alternative<std::monostate>(v))
    return std::string("nil");
  if (std::holds_alternative<double>(v))
    return std::string("number");
  if (std::holds_alternative<uint8_t>(v))
    return std::string("byte");
  if (std::holds_alternative<std::string>(v))
    return std::string("string");
  if (std::holds_alternative<bool>(v))
    return std::string("bool");
  if (std::holds_alternative<std::shared_ptr<NinCallable>>(v))
    return std::string("function");
  if (std::holds_alternative<std::shared_ptr<NinArray>>(v))
    return std::string("array");
  if (std::holds_alternative<std::shared_ptr<NinModule>>(v))
    return std::string("module");
  if (std::holds_alternative<std::shared_ptr<NinClass>>(v))
    return std::string("class");
  if (std::holds_alternative<std::shared_ptr<NinInstance>>(v))
    return std::string("instance");
  if (std::holds_alternative<std::shared_ptr<NinCoroutine>>(v))
    return std::string("coroutine");
  if (std::holds_alternative<std::shared_ptr<NinNative>>(v))
    return std::get<std::shared_ptr<NinNative>>(v)->typeName;
  return std::string("unknown");
}

inline bool checkArgs(Value arg, std::string type) {
  return (type == getType(arg));
}

inline std::string b64Encode(const std::string &in) {
  static const char table[] =
      "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
  std::string out;
  out.reserve((in.size() + 2) / 3 * 4);
  for (size_t i = 0; i < in.size(); i += 3) {
    size_t left = in.size() - i;
    uint32_t n = static_cast<unsigned char>(in[i]) << 16;
    if (left > 1)
      n |= static_cast<unsigned char>(in[i + 1]) << 8;
    if (left > 2)
      n |= static_cast<unsigned char>(in[i + 2]);
    out += table[(n >> 18) & 63];
    out += table[(n >> 12) & 63];
    out += left > 1 ? table[(n >> 6) & 63] : '=';
    out += left > 2 ? table[n & 63] : '=';
  }
  return out;
}

inline std::string b64Decode(const std::string &in) {
  auto fail = []() {
    throw std::runtime_error("b64_decode(): invalid base64 input.");
  };
  if (in.size() % 4 != 0)
    fail();
  size_t pad = 0;
  while (pad < 2 && pad < in.size() && in[in.size() - 1 - pad] == '=')
    pad++;
  std::string out;
  out.reserve(in.size() / 4 * 3);
  uint32_t buffer = 0;
  int bits = 0;
  for (size_t i = 0; i < in.size() - pad; i++) {
    char c = in[i];
    int v = 0;
    if (c >= 'A' && c <= 'Z')
      v = c - 'A';
    else if (c >= 'a' && c <= 'z')
      v = c - 'a' + 26;
    else if (c >= '0' && c <= '9')
      v = c - '0' + 52;
    else if (c == '+')
      v = 62;
    else if (c == '/')
      v = 63;
    else
      fail();
    buffer = ((buffer << 6) | v) & 0xFFFFFF;
    bits += 6;
    if (bits >= 8) {
      bits -= 8;
      out += static_cast<char>((buffer >> bits) & 0xFF);
    }
  }
  return out;
}
