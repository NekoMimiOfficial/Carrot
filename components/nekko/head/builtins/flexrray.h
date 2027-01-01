#pragma once
#include "utils/bindingtools.h"
#include "utils/ctypeutils.h"
#include "utils/flexdata.h"
#include "utils/flexjson.h"
#include "utils/flexxml.h"
#include "utils/methods.h"
#include "value.h"

inline const std::string &flexString(const Value &v, const char *fn) {
  if (auto *s = std::get_if<std::string>(&v))
    return *s;
  throw std::runtime_error(std::string(fn) + "(): expects a string argument.");
}

inline bool flexDeepEqual(const Value &a, const Value &b, int depth) {
  flexCheckDepth(depth);
  auto mapA = flexUnwrap(a), mapB = flexUnwrap(b);
  if (mapA && mapB) {
    if (mapA == mapB)
      return true;
    if (mapA->items.size() != mapB->items.size())
      return false;
    for (const auto &key : mapA->keys) {
      auto it = mapB->items.find(key);
      if (it == mapB->items.end() ||
          !flexDeepEqual(mapA->items.at(key), it->second, depth + 1))
        return false;
    }
    return true;
  }
  auto *arrA = std::get_if<std::shared_ptr<NinArray>>(&a);
  auto *arrB = std::get_if<std::shared_ptr<NinArray>>(&b);
  if (arrA && arrB) {
    if (*arrA == *arrB)
      return true;
    if ((*arrA)->elements.size() != (*arrB)->elements.size())
      return false;
    for (size_t i = 0; i < (*arrA)->elements.size(); i++)
      if (!flexDeepEqual((*arrA)->elements[i], (*arrB)->elements[i], depth + 1))
        return false;
    return true;
  }
  return isEqual(a, b);
}

inline Value flexWrap(std::shared_ptr<FlexMap> map) {
  auto native = std::make_shared<NinNative>();
  native->typeName = "flexrray";
  native->data = map;
  bindFields(
      native,
      {
          {"get", nativeMethod("get", 1,
                               [map](std::vector<Value> &args) -> Value {
                                 auto it = map->items.find(
                                     flexString(args[0], "get"));
                                 if (it == map->items.end())
                                   return std::monostate{};
                                 return it->second;
                               })},
          {"set", nativeMethod("set", 2,
                               [map](std::vector<Value> &args) -> Value {
                                 map->set(flexString(args[0], "set"), args[1]);
                                 return std::monostate{};
                               })},
          {"search", nativeMethod("search", 1,
                                  [map](std::vector<Value> &args) -> Value {
                                    for (const auto &key : map->keys)
                                      if (flexDeepEqual(map->items.at(key),
                                                        args[0], 0))
                                        return key;
                                    return -1.0;
                                  })},
          {"len", nativeMethod("len", 0,
                               [map](std::vector<Value> &) -> Value {
                                 return static_cast<double>(map->keys.size());
                               })},
          {"hasType", nativeMethod("hasType", 1,
                                   [map](std::vector<Value> &args) -> Value {
                                     const std::string &type =
                                         flexString(args[0], "hasType");
                                     for (const auto &entry : map->items)
                                       if (getType(entry.second) == type)
                                         return true;
                                     return false;
                                   })},
          {"dump", nativeMethod("dump", 1,
                                [map](std::vector<Value> &args) -> Value {
                                  const std::string &format =
                                      flexString(args[0], "dump");
                                  if (format == "json")
                                    return flexJsonDump(flexWrap(map));
                                  if (format == "xml")
                                    return flexXmlDump(flexWrap(map));
                                  throw std::runtime_error(
                                      "dump(): unknown format '" + format +
                                      "'.");
                                })},
          {"load",
           nativeMethod("load", 2,
                        [map](std::vector<Value> &args) -> Value {
                          const std::string &text = flexString(args[0], "load");
                          const std::string &format =
                              flexString(args[1], "load");
                          Value loaded;
                          if (format == "json")
                            loaded = flexJsonLoad(text);
                          else if (format == "xml")
                            loaded = flexXmlLoad(text);
                          else
                            throw std::runtime_error(
                                "load(): unknown format '" + format + "'.");
                          auto source = flexUnwrap(loaded);
                          if (!source)
                            throw std::runtime_error(
                                "load(): top level must be an object.");
                          *map = std::move(*source);
                          return std::monostate{};
                        })},
      });
  native->setField = [](const std::string &, Value) {
    throw std::runtime_error("flexrray: use .set(key, value) to add values.");
  };
  return native;
}

struct FlexrrayFn : NinCallable {
  int arity() override { return 0; }
  std::string name() override { return "flexrray"; }
  Value call(std::vector<Value>) override {
    return flexWrap(std::make_shared<FlexMap>());
  }
};
