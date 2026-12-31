#pragma once
#include "utils/ctypeutils.h"
#include "utils/methods.h"
#include "value.h"

struct B64EncodeFn : NinCallable {
  int arity() override { return 1; }
  std::string name() override { return "b64_encode"; }
  Value call(std::vector<Value> args) override {
    return b64Encode(valueToString(args[0]));
  }
};

struct B64DecodeFn : NinCallable {
  int arity() override { return 1; }
  std::string name() override { return "b64_decode"; }
  Value call(std::vector<Value> args) override {
    return b64Decode(valueToString(args[0]));
  }
};
