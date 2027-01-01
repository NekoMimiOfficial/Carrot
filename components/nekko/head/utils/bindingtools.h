#pragma once
#include "lang.h"
#include "value.h"
#include <cmath>
#include <limits>
#include <map>
#include <stdexcept>
#include <type_traits>

struct NativeField {
  std::function<Value()> get;
  std::function<void(Value)> set;
};

struct NativeTypeError {
  const char *expected;
};

template <typename T> Value nativeToValue(const T &v) {
  if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool> &&
                !std::is_same_v<T, uint8_t>)
    return static_cast<double>(v);
  else
    return Value(v);
}

template <typename T> T nativeFromValue(const Value &v) {
  if constexpr (std::is_same_v<T, Value>) {
    return v;
  } else if constexpr (std::is_arithmetic_v<T> && !std::is_same_v<T, bool> &&
                       !std::is_same_v<T, uint8_t>) {
    auto *d = std::get_if<double>(&v);
    if (!d)
      throw NativeTypeError{"number"};
    if constexpr (std::is_integral_v<T>) {
      if (*d != std::floor(*d) ||
          *d < static_cast<double>(std::numeric_limits<T>::min()) ||
          *d >= static_cast<double>(std::numeric_limits<T>::max()) + 1.0)
        throw NativeTypeError{"integer in range"};
    }
    return static_cast<T>(*d);
  } else {
    if (auto *p = std::get_if<T>(&v))
      return *p;
    if constexpr (std::is_same_v<T, bool>)
      throw NativeTypeError{"bool"};
    else if constexpr (std::is_same_v<T, std::string>)
      throw NativeTypeError{"string"};
    else if constexpr (std::is_same_v<T, uint8_t>)
      throw NativeTypeError{"byte"};
    else
      throw NativeTypeError{"matching type"};
  }
}

template <typename T, typename C, typename M>
NativeField nativeReadOnly(std::shared_ptr<T> obj, M C::*member) {
  return {[obj, member]() -> Value { return nativeToValue((*obj).*member); },
          nullptr};
}

template <typename T, typename C, typename M>
NativeField nativeField(std::shared_ptr<T> obj, M C::*member) {
  NativeField field = nativeReadOnly(obj, member);
  if constexpr (!std::is_const_v<M>)
    field.set = [obj, member](Value v) {
      (*obj).*member = nativeFromValue<M>(v);
    };
  return field;
}

struct NativeFunction : NinCallable {
  std::string functionName;
  int argc;
  std::function<Value(std::vector<Value> &)> body;

  NativeFunction(std::string n, int a,
                 std::function<Value(std::vector<Value> &)> b)
      : functionName(std::move(n)), argc(a), body(std::move(b)) {}

  int arity() override { return argc; }
  std::string name() override { return functionName; }
  Value call(std::vector<Value> args) override {
    if (static_cast<int>(args.size()) != argc)
      throw std::runtime_error(functionName + "(): expects " +
                               std::to_string(argc) + " argument(s).");
    return body(args);
  }
};

inline NativeField
nativeMethod(std::string name, int argc,
             std::function<Value(std::vector<Value> &)> body) {
  std::shared_ptr<NinCallable> fn =
      std::make_shared<NativeFunction>(std::move(name), argc, std::move(body));
  return {[fn]() -> Value { return fn; }, nullptr};
}

inline void bindFields(const std::shared_ptr<NinNative> &native,
                       std::map<std::string, NativeField> fields) {
  auto table =
      std::make_shared<std::map<std::string, NativeField>>(std::move(fields));

  native->getField = [table](const std::string &name) -> Value {
    auto it = table->find(name);
    if (it == table->end())
      throw std::runtime_error(LOC(UNDEF_PROPERTY, name));
    return it->second.get();
  };

  native->setField = [table, type = native->typeName](const std::string &name,
                                                      Value v) {
    auto it = table->find(name);
    if (it == table->end())
      throw std::runtime_error(LOC(UNDEF_PROPERTY, name));
    if (!it->second.set)
      throw std::runtime_error(LOC(PROBE_READ_ONLY, type));
    try {
      it->second.set(std::move(v));
    } catch (const NativeTypeError &e) {
      throw std::runtime_error(LOC(NATIVE_FIELD_TYPE, name, e.expected));
    }
  };

  native->listFields = [table]() {
    std::vector<std::string> names;
    for (const auto &entry : *table)
      names.push_back(entry.first);
    return names;
  };
}
