#include "net.hpp"
#include <cctype>
#include <climits>
#include <cmath>
#include <cstdint>
#include <mutex>
#include <sstream>
#include <stdexcept>
#include <utility>

namespace {

std::mutex g_curlLifecycleMutex;
bool g_curlInitialized = false;

struct CurlEasyDeleter {
  void operator()(CURL *handle) const noexcept {
    if (handle) {
      curl_easy_cleanup(handle);
    }
  }
};

struct CurlSlistDeleter {
  void operator()(struct curl_slist *list) const noexcept {
    if (list) {
      curl_slist_free_all(list);
    }
  }
};

using UniqueCurl = std::unique_ptr<CURL, CurlEasyDeleter>;
using UniqueSlist = std::unique_ptr<struct curl_slist, CurlSlistDeleter>;

std::string toLowerAscii(std::string s) {
  for (char &ch : s) {
    ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
  }
  return s;
}

std::string toUpperAscii(std::string s) {
  for (char &ch : s) {
    ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
  }
  return s;
}

std::string trimAscii(std::string s) {
  const auto first = s.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const auto last = s.find_last_not_of(" \t\r\n");
  return s.substr(first, last - first + 1);
}

bool containsCrlf(const std::string &s) {
  return s.find('\r') != std::string::npos || s.find('\n') != std::string::npos;
}

void appendHeader(UniqueSlist &chunk, const std::string &name,
                  const std::string &value) {
  const std::string cleanName = trimAscii(name);
  const std::string cleanValue = trimAscii(value);
  if (cleanName.empty() || containsCrlf(cleanName) ||
      containsCrlf(cleanValue)) {
    throw std::runtime_error("Invalid HTTP header name or value.");
  }
  const std::string line = cleanName + ": " + cleanValue;
  struct curl_slist *next = curl_slist_append(chunk.get(), line.c_str());
  if (!next) {
    throw std::runtime_error("Failed to append HTTP header.");
  }
  (void)chunk.release();
  chunk.reset(next);
}

void appendRawHeader(UniqueSlist &chunk, const std::string &line) {
  if (line.empty() || containsCrlf(line)) {
    throw std::runtime_error("Invalid HTTP header line.");
  }
  struct curl_slist *next = curl_slist_append(chunk.get(), line.c_str());
  if (!next) {
    throw std::runtime_error("Failed to append HTTP header.");
  }
  (void)chunk.release();
  chunk.reset(next);
}

size_t WriteCallback(void *contents, size_t size, size_t nmemb, void *userp) {
  const size_t totalSize = size * nmemb;
  auto *str = static_cast<std::string *>(userp);
  str->append(static_cast<const char *>(contents), totalSize);
  return totalSize;
}

size_t HeaderCallback(char *buffer, size_t size, size_t nitems,
                      void *userdata) {
  const size_t totalSize = size * nitems;
  auto *headersMap =
      static_cast<std::unordered_map<std::string, std::string> *>(userdata);
  const std::string line(buffer, totalSize);

  const size_t colonPos = line.find(':');
  if (colonPos != std::string::npos) {
    std::string key = toLowerAscii(trimAscii(line.substr(0, colonPos)));
    std::string val = trimAscii(line.substr(colonPos + 1));
    (*headersMap)[std::move(key)] = std::move(val);
  }
  return totalSize;
}

std::string
buildQueryString(CURL *curl, const std::string &url,
                 const std::unordered_map<std::string, std::string> &params) {
  if (params.empty()) {
    return url;
  }

  std::ostringstream ss;
  ss << url;
  if (url.find('?') == std::string::npos) {
    ss << '?';
  } else if (url.back() != '?' && url.back() != '&') {
    ss << '&';
  }

  bool first = true;
  for (const auto &kv : params) {
    if (!first) {
      ss << '&';
    }
    char *encKey = curl_easy_escape(curl, kv.first.c_str(),
                                    static_cast<int>(kv.first.length()));
    char *encVal = curl_easy_escape(curl, kv.second.c_str(),
                                    static_cast<int>(kv.second.length()));
    if (encKey && encVal) {
      ss << encKey << '=' << encVal;
    }
    if (encKey) {
      curl_free(encKey);
    }
    if (encVal) {
      curl_free(encVal);
    }
    first = false;
  }
  return ss.str();
}

void appendInstanceFieldsToHeaders(const Value &val, UniqueSlist &chunk) {
  if (!std::holds_alternative<std::shared_ptr<NinInstance>>(val)) {
    return;
  }
  auto inst = std::get<std::shared_ptr<NinInstance>>(val);
  if (!inst) {
    return;
  }
  for (const auto &kv : inst->fields) {
    appendHeader(chunk, kv.first, valueToString(kv.second));
  }
}

long timeoutSecondsToMs(double sec) {
  if (!std::isfinite(sec) || sec <= 0.0) {
    return 0L;
  }
  const double ms = sec * 1000.0;
  if (ms >= static_cast<double>(LONG_MAX)) {
    return LONG_MAX;
  }
  return static_cast<long>(ms);
}

Value performRequest(std::string method, std::vector<Value> &args,
                     std::unordered_map<std::string, Value> &kwargs,
                     SessionData *session = nullptr) {
  carrot_net_ensure_curl_init();

  std::string url;
  if (!args.empty() && std::holds_alternative<std::string>(args[0])) {
    url = std::get<std::string>(args[0]);
  } else if (kwargs.count("url") &&
             std::holds_alternative<std::string>(kwargs["url"])) {
    url = std::get<std::string>(kwargs["url"]);
  } else {
    throw std::runtime_error("request requires a valid URL string.");
  }

  std::unique_lock<std::mutex> sessionLock;
  CURL *curl = nullptr;
  UniqueCurl ownedCurl;
  if (session) {
    sessionLock = std::unique_lock<std::mutex>(session->mutex);
    curl = session->curl;
    if (!curl) {
      throw std::runtime_error("Session cURL handle is not initialized.");
    }
    curl_easy_reset(curl);
    curl_easy_setopt(curl, CURLOPT_COOKIEFILE, "");
  } else {
    ownedCurl.reset(curl_easy_init());
    curl = ownedCurl.get();
    if (!curl) {
      throw std::runtime_error("Failed to initialize libcurl handle.");
    }
  }

  UniqueSlist chunk;
  std::string responseBody;
  std::unordered_map<std::string, std::string> responseHeaders;

  std::unordered_map<std::string, std::string> queryParams;
  if (kwargs.count("params") &&
      std::holds_alternative<std::shared_ptr<NinInstance>>(kwargs["params"])) {
    auto inst = std::get<std::shared_ptr<NinInstance>>(kwargs["params"]);
    if (inst) {
      for (const auto &kv : inst->fields) {
        queryParams[kv.first] = valueToString(kv.second);
      }
    }
  }
  url = buildQueryString(curl, url, queryParams);
  curl_easy_setopt(curl, CURLOPT_URL, url.c_str());

  const std::string upperReq = toUpperAscii(std::move(method));

  if (upperReq == "GET") {
    curl_easy_setopt(curl, CURLOPT_HTTPGET, 1L);
  } else if (upperReq == "POST") {
    curl_easy_setopt(curl, CURLOPT_POST, 1L);
  } else if (upperReq == "HEAD") {
    curl_easy_setopt(curl, CURLOPT_NOBODY, 1L);
  } else if (upperReq == "PUT" || upperReq == "DELETE" || upperReq == "PATCH" ||
             upperReq == "OPTIONS") {
    curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, upperReq.c_str());
  }

  if (session) {
    for (const auto &kv : session->headers) {
      appendHeader(chunk, kv.first, kv.second);
    }
  }

  if (kwargs.count("headers")) {
    appendInstanceFieldsToHeaders(kwargs["headers"], chunk);
  }

  std::string postData;
  if (kwargs.count("json")) {
    postData = valueToString(kwargs["json"]);
    appendRawHeader(chunk, "Content-Type: application/json");
  } else if (kwargs.count("data")) {
    postData = valueToString(kwargs["data"]);
  }

  if (!postData.empty()) {
    curl_easy_setopt(curl, CURLOPT_POSTFIELDS, postData.c_str());
    curl_easy_setopt(curl, CURLOPT_POSTFIELDSIZE,
                     static_cast<long>(postData.length()));
  }

  if (kwargs.count("timeout") &&
      std::holds_alternative<double>(kwargs["timeout"])) {
    const long timeoutMs =
        timeoutSecondsToMs(std::get<double>(kwargs["timeout"]));
    if (timeoutMs > 0L) {
      curl_easy_setopt(curl, CURLOPT_TIMEOUT_MS, timeoutMs);
    }
  }

  long allowRedirects = 1L;
  if (kwargs.count("allow_redirects") &&
      std::holds_alternative<bool>(kwargs["allow_redirects"])) {
    allowRedirects = std::get<bool>(kwargs["allow_redirects"]) ? 1L : 0L;
  }
  curl_easy_setopt(curl, CURLOPT_FOLLOWLOCATION, allowRedirects);

  if (kwargs.count("verify") &&
      std::holds_alternative<bool>(kwargs["verify"])) {
    const bool verify = std::get<bool>(kwargs["verify"]);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, verify ? 1L : 0L);
    curl_easy_setopt(curl, CURLOPT_SSL_VERIFYHOST, verify ? 2L : 0L);
  }

  if (chunk) {
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, chunk.get());
  }

  curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, WriteCallback);
  curl_easy_setopt(curl, CURLOPT_WRITEDATA, &responseBody);
  curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, HeaderCallback);
  curl_easy_setopt(curl, CURLOPT_HEADERDATA, &responseHeaders);

  const CURLcode res = curl_easy_perform(curl);
  if (res != CURLE_OK) {
    throw std::runtime_error("cURL Request Failed: " +
                             std::string(curl_easy_strerror(res)));
  }

  long statusCode = 0;
  double totalTime = 0.0;
  curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, &statusCode);
  curl_easy_getinfo(curl, CURLINFO_TOTAL_TIME, &totalTime);

  auto respClass = std::make_shared<NinClass>("Response");
  auto responseInst = std::make_shared<NinInstance>(respClass);
  responseInst->fields["status_code"] = static_cast<double>(statusCode);
  responseInst->fields["text"] = responseBody;
  responseInst->fields["url"] = url;
  responseInst->fields["ok"] = (statusCode >= 200 && statusCode < 400);
  responseInst->fields["elapsed"] = totalTime;

  std::weak_ptr<NinInstance> weakResp = responseInst;
  responseInst->fields["raise_for_status"] =
      std::make_shared<RaiseForStatusFn>(weakResp);

  std::vector<Value> byteElements;
  byteElements.reserve(responseBody.size());
  for (unsigned char c : responseBody) {
    byteElements.push_back(static_cast<uint8_t>(c));
  }
  responseInst->fields["content"] = std::make_shared<NinArray>(byteElements);

  auto headersClass = std::make_shared<NinClass>("Headers");
  auto headersInst = std::make_shared<NinInstance>(headersClass);
  for (const auto &kv : responseHeaders) {
    headersInst->fields[kv.first] = kv.second;
  }
  responseInst->fields["headers"] = headersInst;

  return responseInst;
}

} // namespace

void carrot_net_ensure_curl_init() {
  std::lock_guard<std::mutex> lock(g_curlLifecycleMutex);
  if (!g_curlInitialized) {
    const CURLcode rc = curl_global_init(CURL_GLOBAL_ALL);
    if (rc != CURLE_OK) {
      throw std::runtime_error("curl_global_init failed: " +
                               std::string(curl_easy_strerror(rc)));
    }
    g_curlInitialized = true;
  }
}

void carrot_net_shutdown() {
  std::lock_guard<std::mutex> lock(g_curlLifecycleMutex);
  if (g_curlInitialized) {
    curl_global_cleanup();
    g_curlInitialized = false;
  }
}

SessionData::SessionData() {
  carrot_net_ensure_curl_init();
  curl = curl_easy_init();
  if (!curl) {
    throw std::runtime_error("Failed to initialize Session cURL handle.");
  }
  curl_easy_setopt(curl, CURLOPT_COOKIEFILE, "");
}

SessionData::~SessionData() {
  std::lock_guard<std::mutex> lock(mutex);
  if (curl) {
    curl_easy_cleanup(curl);
    curl = nullptr;
  }
}

RaiseForStatusFn::RaiseForStatusFn(std::weak_ptr<NinInstance> resp)
    : weakResp(std::move(resp)) {}

int RaiseForStatusFn::arity() { return 0; }
std::string RaiseForStatusFn::name() { return "raise_for_status"; }
bool RaiseForStatusFn::isVariadic() { return true; }

Value RaiseForStatusFn::call(std::vector<Value> args) {
  return callWithKwargs(std::move(args), {});
}

Value RaiseForStatusFn::callWithKwargs(
    std::vector<Value>, std::unordered_map<std::string, Value> kwargs) {
  if (!kwargs.empty()) {
    throw std::runtime_error(
        "'raise_for_status' does not accept keyword arguments.");
  }

  auto inst = weakResp.lock();
  if (!inst) {
    throw std::runtime_error("Response instance no longer exists.");
  }

  double status = 0;
  if (inst->fields.count("status_code") &&
      std::holds_alternative<double>(inst->fields["status_code"])) {
    status = std::get<double>(inst->fields["status_code"]);
  }
  if (status >= 400) {
    std::string urlStr = "URL";
    if (inst->fields.count("url") &&
        std::holds_alternative<std::string>(inst->fields["url"])) {
      urlStr = std::get<std::string>(inst->fields["url"]);
    }
    throw std::runtime_error("HTTPError: Status " +
                             std::to_string(static_cast<int>(status)) +
                             " for " + urlStr);
  }
  return std::monostate{};
}

int NetInitFn::arity() { return 0; }
std::string NetInitFn::name() { return "net_init"; }
bool NetInitFn::isVariadic() { return false; }

Value NetInitFn::call(std::vector<Value> args) {
  return callWithKwargs(std::move(args), {});
}

Value NetInitFn::callWithKwargs(std::vector<Value>,
                                std::unordered_map<std::string, Value> kwargs) {
  if (!kwargs.empty()) {
    throw std::runtime_error("'net_init' does not accept keyword arguments.");
  }
  carrot_net_ensure_curl_init();
  return true;
}

int NetShutdownFn::arity() { return 0; }
std::string NetShutdownFn::name() { return "net_shutdown"; }
bool NetShutdownFn::isVariadic() { return false; }

Value NetShutdownFn::call(std::vector<Value> args) {
  return callWithKwargs(std::move(args), {});
}

Value NetShutdownFn::callWithKwargs(
    std::vector<Value>, std::unordered_map<std::string, Value> kwargs) {
  if (!kwargs.empty()) {
    throw std::runtime_error(
        "'net_shutdown' does not accept keyword arguments.");
  }
  carrot_net_shutdown();
  return true;
}

HttpMethodFn::HttpMethodFn(std::string method, int arityCount,
                           std::shared_ptr<SessionData> s)
    : methodName(std::move(method)), minArity(arityCount),
      session(std::move(s)) {}

int HttpMethodFn::arity() { return minArity; }
std::string HttpMethodFn::name() { return toLowerAscii(methodName); }
bool HttpMethodFn::isVariadic() { return true; }

Value HttpMethodFn::call(std::vector<Value> args) {
  return callWithKwargs(std::move(args), {});
}

Value HttpMethodFn::callWithKwargs(
    std::vector<Value> args, std::unordered_map<std::string, Value> kwargs) {
  if (toUpperAscii(methodName) == "REQUEST") {
    std::string method;
    if (!args.empty() && std::holds_alternative<std::string>(args[0])) {
      method = std::get<std::string>(args[0]);
      args.erase(args.begin());
    } else if (kwargs.count("method") &&
               std::holds_alternative<std::string>(kwargs["method"])) {
      method = std::get<std::string>(kwargs["method"]);
    } else {
      throw std::runtime_error("request expects an HTTP method string.");
    }
    return performRequest(std::move(method), args, kwargs, session.get());
  }
  return performRequest(methodName, args, kwargs, session.get());
}

int SessionConstructorFn::arity() { return 0; }
std::string SessionConstructorFn::name() { return "Session"; }
bool SessionConstructorFn::isVariadic() { return true; }

Value SessionConstructorFn::call(std::vector<Value> args) {
  return callWithKwargs(std::move(args), {});
}

Value SessionConstructorFn::callWithKwargs(
    std::vector<Value>, std::unordered_map<std::string, Value> kwargs) {
  if (!kwargs.empty()) {
    throw std::runtime_error("'Session' does not accept keyword arguments.");
  }

  auto sessionData = std::make_shared<SessionData>();
  auto klass = std::make_shared<NinClass>("Session");
  auto inst = std::make_shared<NinInstance>(klass);

  inst->fields["get"] = std::make_shared<GetFn>("GET", 1, sessionData);
  inst->fields["post"] = std::make_shared<PostFn>("POST", 0, sessionData);
  inst->fields["put"] = std::make_shared<PutFn>("PUT", 1, sessionData);
  inst->fields["delete"] = std::make_shared<DeleteFn>("DELETE", 1, sessionData);
  inst->fields["patch"] = std::make_shared<PatchFn>("PATCH", 1, sessionData);
  inst->fields["head"] = std::make_shared<HeadFn>("HEAD", 1, sessionData);
  inst->fields["options"] =
      std::make_shared<OptionsFn>("OPTIONS", 1, sessionData);
  inst->fields["request"] =
      std::make_shared<RequestFn>("REQUEST", 1, sessionData);

  return inst;
}
