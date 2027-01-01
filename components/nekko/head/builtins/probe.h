#pragma once
#include "nin_types.h"
#include "utils/ctypeutils.h"
#include "value.h"
#include <algorithm>
#include <optional>
#include <set>

inline const std::string &probeName(const Value &v, const char *fn) {
  if (auto *s = std::get_if<std::string>(&v))
    return *s;
  throw std::runtime_error(LOC(PROBE_NAME_NOT_STRING, fn));
}

inline std::optional<Value> probeFind(const Value &obj, const std::string &name,
                                      const char *fn) {
  if (auto *inst = std::get_if<std::shared_ptr<NinInstance>>(&obj)) {
    auto field = (*inst)->fields.find(name);
    if (field != (*inst)->fields.end())
      return field->second;
    auto method = (*inst)->klass->methods.find(name);
    if (method != (*inst)->klass->methods.end())
      return Value(makeBoundMethod(*inst, method->second));
    return std::nullopt;
  }
  if (auto *klass = std::get_if<std::shared_ptr<NinClass>>(&obj)) {
    auto method = (*klass)->methods.find(name);
    if (method != (*klass)->methods.end())
      return Value(method->second);
    return std::nullopt;
  }
  if (auto *mod = std::get_if<std::shared_ptr<NinModule>>(&obj)) {
    auto member = (*mod)->members.find(name);
    if (member != (*mod)->members.end())
      return member->second;
    return std::nullopt;
  }
  if (auto *native = std::get_if<std::shared_ptr<NinNative>>(&obj)) {
    if ((*native)->listFields) {
      auto names = (*native)->listFields();
      if (std::find(names.begin(), names.end(), name) == names.end() ||
          !(*native)->getField)
        return std::nullopt;
    }
    if ((*native)->getField)
      return (*native)->getField(name);
    return std::nullopt;
  }
  throw std::runtime_error(LOC(PROBE_UNSUPPORTED_TYPE, fn, getType(obj)));
}

struct ProbeGetattrFn : NinCallable {
  int arity() override { return 2; }
  std::string name() override { return "getattr"; }
  Value call(std::vector<Value> args) override {
    const std::string &attr = probeName(args[1], "getattr");
    if (auto *native = std::get_if<std::shared_ptr<NinNative>>(&args[0]))
      if ((*native)->getField)
        return (*native)->getField(attr);
    if (auto found = probeFind(args[0], attr, "getattr"))
      return *found;
    if (std::holds_alternative<std::shared_ptr<NinModule>>(args[0]))
      throw std::runtime_error(LOC(MODULE_NO_MEMBER, attr));
    throw std::runtime_error(LOC(UNDEF_PROPERTY, attr));
  }
};

struct ProbeHasattrFn : NinCallable {
  int arity() override { return 2; }
  std::string name() override { return "hasattr"; }
  Value call(std::vector<Value> args) override {
    const std::string &attr = probeName(args[1], "hasattr");
    auto *native = std::get_if<std::shared_ptr<NinNative>>(&args[0]);
    try {
      return probeFind(args[0], attr, "hasattr").has_value();
    } catch (const std::exception &) {
      if (native)
        return false;
      throw;
    }
  }
};

struct ProbeSetattrFn : NinCallable {
  int arity() override { return 3; }
  std::string name() override { return "setattr"; }
  Value call(std::vector<Value> args) override {
    const std::string &attr = probeName(args[1], "setattr");
    if (auto *inst = std::get_if<std::shared_ptr<NinInstance>>(&args[0])) {
      (*inst)->fields[attr] = args[2];
    } else if (auto *mod = std::get_if<std::shared_ptr<NinModule>>(&args[0])) {
      (*mod)->members[attr] = args[2];
    } else if (auto *native =
                   std::get_if<std::shared_ptr<NinNative>>(&args[0])) {
      if (!(*native)->setField)
        throw std::runtime_error(LOC(PROBE_READ_ONLY, getType(args[0])));
      (*native)->setField(attr, args[2]);
    } else if (std::holds_alternative<std::shared_ptr<NinClass>>(args[0])) {
      throw std::runtime_error(LOC(PROBE_READ_ONLY, getType(args[0])));
    } else {
      throw std::runtime_error(
          LOC(PROBE_UNSUPPORTED_TYPE, "setattr", getType(args[0])));
    }
    return std::monostate{};
  }
};

struct ProbeListattrFn : NinCallable {
  int arity() override { return 1; }
  std::string name() override { return "listattr"; }
  Value call(std::vector<Value> args) override {
    std::set<std::string> names;
    if (auto *inst = std::get_if<std::shared_ptr<NinInstance>>(&args[0])) {
      for (const auto &entry : (*inst)->fields)
        names.insert(entry.first);
      for (const auto &entry : (*inst)->klass->methods)
        names.insert(entry.first);
    } else if (auto *klass = std::get_if<std::shared_ptr<NinClass>>(&args[0])) {
      for (const auto &entry : (*klass)->methods)
        names.insert(entry.first);
    } else if (auto *mod = std::get_if<std::shared_ptr<NinModule>>(&args[0])) {
      for (const auto &entry : (*mod)->members)
        names.insert(entry.first);
    } else if (auto *native =
                   std::get_if<std::shared_ptr<NinNative>>(&args[0])) {
      if (!(*native)->listFields)
        throw std::runtime_error(LOC(PROBE_NOT_LISTABLE, getType(args[0])));
      for (auto &entry : (*native)->listFields())
        names.insert(entry);
    } else {
      throw std::runtime_error(
          LOC(PROBE_UNSUPPORTED_TYPE, "listattr", getType(args[0])));
    }
    auto result = std::make_shared<NinArray>();
    for (const auto &entry : names)
      result->elements.push_back(entry);
    return result;
  }
};

inline std::shared_ptr<NinInstance> ProbeTools() {
  auto klass = std::make_shared<NinClass>("__builtin_cl_02");
  auto inst = std::make_shared<NinInstance>(klass);

  inst->fields["getattr"] = std::make_shared<ProbeGetattrFn>();
  inst->fields["hasattr"] = std::make_shared<ProbeHasattrFn>();
  inst->fields["setattr"] = std::make_shared<ProbeSetattrFn>();
  inst->fields["listattr"] = std::make_shared<ProbeListattrFn>();

  return inst;
}
