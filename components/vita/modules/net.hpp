#pragma once

#include "carrot_module.h"
#include <curl/curl.h>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

struct SessionData {
  CURL *curl = nullptr;
  std::unordered_map<std::string, std::string> headers;
  mutable std::mutex mutex;

  SessionData();
  ~SessionData();

  SessionData(const SessionData &) = delete;
  SessionData &operator=(const SessionData &) = delete;
};

struct RaiseForStatusFn : NinCallable {
  std::weak_ptr<NinInstance> weakResp;

  explicit RaiseForStatusFn(std::weak_ptr<NinInstance> resp);

  int arity() override;
  std::string name() override;
  bool isVariadic() override;

  Value call(std::vector<Value> args) override;
  Value callWithKwargs(std::vector<Value> args,
                       std::unordered_map<std::string, Value> kwargs) override;
};

struct HttpMethodFn : NinCallable {
  std::string methodName;
  int minArity;
  std::shared_ptr<SessionData> session;

  HttpMethodFn(std::string method, int arityCount,
               std::shared_ptr<SessionData> s = nullptr);

  int arity() override;
  std::string name() override;
  bool isVariadic() override;

  Value call(std::vector<Value> args) override;
  Value callWithKwargs(std::vector<Value> args,
                       std::unordered_map<std::string, Value> kwargs) override;
};

struct NetInitFn : NinCallable {
  int arity() override;
  std::string name() override;
  bool isVariadic() override;

  Value call(std::vector<Value> args) override;
  Value callWithKwargs(std::vector<Value> args,
                       std::unordered_map<std::string, Value> kwargs) override;
};

struct NetShutdownFn : NinCallable {
  int arity() override;
  std::string name() override;
  bool isVariadic() override;

  Value call(std::vector<Value> args) override;
  Value callWithKwargs(std::vector<Value> args,
                       std::unordered_map<std::string, Value> kwargs) override;
};

using GetFn = HttpMethodFn;
using PostFn = HttpMethodFn;
using PutFn = HttpMethodFn;
using DeleteFn = HttpMethodFn;
using PatchFn = HttpMethodFn;
using HeadFn = HttpMethodFn;
using OptionsFn = HttpMethodFn;
using RequestFn = HttpMethodFn;

struct SessionConstructorFn : NinCallable {
  int arity() override;
  std::string name() override;
  bool isVariadic() override;

  Value call(std::vector<Value> args) override;
  Value callWithKwargs(std::vector<Value> args,
                       std::unordered_map<std::string, Value> kwargs) override;
};

void carrot_net_ensure_curl_init();
void carrot_net_shutdown();
