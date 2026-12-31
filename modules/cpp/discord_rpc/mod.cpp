#include "carrot_module.h"
#include "nekocord++.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>

#ifdef _WIN32
#define CARROT_EXPORT __declspec(dllexport)
#else
#define CARROT_EXPORT
#endif

using Kwargs = std::unordered_map<std::string, Value>;

struct DiscordSession {
  discord_rpc::Client client;
  std::optional<discord_rpc::Activity> activity;
  std::string clientId;
  std::mutex mutex;
  std::atomic<bool> running{true};
  std::atomic<bool> connected{false};
  std::thread loopThread;

  explicit DiscordSession(std::string id) : clientId(std::move(id)) {
    loopThread = std::thread([this]() { loop(); });
  }

  ~DiscordSession() { stop(); }

  void loop() {
    auto nextAttempt = std::chrono::steady_clock::now();
    while (running) {
      {
        std::lock_guard<std::mutex> lock(mutex);
        if (client.connected()) {
          client.poll_events();
        } else if (std::chrono::steady_clock::now() >= nextAttempt) {
          if (client.connect(clientId) && activity)
            client.set_activity(*activity);
          nextAttempt =
              std::chrono::steady_clock::now() + std::chrono::seconds(2);
        }
        connected = client.connected();
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
  }

  bool update(const discord_rpc::Activity &next) {
    std::lock_guard<std::mutex> lock(mutex);
    if (!running || !discord_rpc::Client::valid_activity(next))
      return false;
    activity = next;
    if (!client.connected())
      return true;
    const bool sent = client.set_activity(next);
    connected = client.connected();
    return sent || !client.connected();
  }

  void clear() {
    std::lock_guard<std::mutex> lock(mutex);
    activity.reset();
    if (client.connected())
      client.clear_activity();
    connected = client.connected();
  }

  void stop() {
    if (!running.exchange(false))
      return;
    if (loopThread.joinable())
      loopThread.join();
    clear();
    std::lock_guard<std::mutex> lock(mutex);
    client.disconnect();
    connected = false;
  }
};

static std::string stringArg(const Kwargs &kwargs, const char *key) {
  auto it = kwargs.find(key);
  if (it != kwargs.end() && std::holds_alternative<std::string>(it->second))
    return std::get<std::string>(it->second);
  return {};
}

static long long numberArg(const Kwargs &kwargs, const char *key) {
  auto it = kwargs.find(key);
  if (it == kwargs.end())
    return 0;
  if (std::holds_alternative<double>(it->second))
    return static_cast<long long>(std::get<double>(it->second));
  if (std::holds_alternative<uint8_t>(it->second))
    return std::get<uint8_t>(it->second);
  if (std::holds_alternative<bool>(it->second))
    return std::get<bool>(it->second) ? 1 : 0;
  return 0;
}

struct UpdatePresenceFn : NinCallable {
  std::shared_ptr<DiscordSession> session;
  explicit UpdatePresenceFn(std::shared_ptr<DiscordSession> s)
      : session(std::move(s)) {}

  int arity() override { return 0; }
  std::string name() override { return "updatePresence"; }
  bool isVariadic() override { return true; }

  Value call(std::vector<Value>) override { return callWithKwargs({}, {}); }

  Value callWithKwargs(std::vector<Value>, Kwargs kwargs) override {
    discord_rpc::Activity activity;

    activity.type =
        static_cast<discord_rpc::ActivityType>(numberArg(kwargs, "type"));
    activity.status_display_type = static_cast<discord_rpc::StatusDisplayType>(
        numberArg(kwargs, "statusDisplayType"));

    activity.state = stringArg(kwargs, "state");
    activity.state_url = stringArg(kwargs, "stateUrl");
    activity.details = stringArg(kwargs, "details");
    activity.details_url = stringArg(kwargs, "detailsUrl");

    activity.timestamps.start = numberArg(kwargs, "startTimestamp");
    activity.timestamps.end = numberArg(kwargs, "endTimestamp");

    activity.assets.large_image = stringArg(kwargs, "largeImageKey");
    activity.assets.large_text = stringArg(kwargs, "largeImageText");
    activity.assets.large_url = stringArg(kwargs, "largeImageUrl");
    activity.assets.small_image = stringArg(kwargs, "smallImageKey");
    activity.assets.small_text = stringArg(kwargs, "smallImageText");
    activity.assets.small_url = stringArg(kwargs, "smallImageUrl");

    activity.party.id = stringArg(kwargs, "partyId");
    activity.party.current_size =
        static_cast<int>(numberArg(kwargs, "partySize"));
    activity.party.max_size = static_cast<int>(numberArg(kwargs, "partyMax"));

    activity.secrets.match = stringArg(kwargs, "matchSecret");
    activity.secrets.join = stringArg(kwargs, "joinSecret");
    activity.secrets.spectate = stringArg(kwargs, "spectateSecret");

    activity.instance = numberArg(kwargs, "instance") != 0;

    auto button = [&](const char *labelKey, const char *urlKey) {
      discord_rpc::Button next{stringArg(kwargs, labelKey),
                               stringArg(kwargs, urlKey)};
      if (!next.label.empty() || !next.url.empty())
        activity.buttons.push_back(std::move(next));
    };

    button("button1_label", "button1_url");
    button("button2_label", "button2_url");

    return session->update(activity);
  }
};

struct ClearPresenceFn : NinCallable {
  std::shared_ptr<DiscordSession> session;
  explicit ClearPresenceFn(std::shared_ptr<DiscordSession> s)
      : session(std::move(s)) {}
  int arity() override { return 0; }
  std::string name() override { return "clearPresence"; }
  Value call(std::vector<Value>) override {
    session->clear();
    return std::monostate{};
  }
};

struct StopFn : NinCallable {
  std::shared_ptr<DiscordSession> session;
  explicit StopFn(std::shared_ptr<DiscordSession> s) : session(std::move(s)) {}
  int arity() override { return 0; }
  std::string name() override { return "stop"; }
  Value call(std::vector<Value>) override {
    session->stop();
    return std::monostate{};
  }
};

struct IsRunningFn : NinCallable {
  std::shared_ptr<DiscordSession> session;
  explicit IsRunningFn(std::shared_ptr<DiscordSession> s)
      : session(std::move(s)) {}
  int arity() override { return 0; }
  std::string name() override { return "isRunning"; }
  Value call(std::vector<Value>) override { return (bool)session->running; }
};

struct IsConnectedFn : NinCallable {
  std::shared_ptr<DiscordSession> session;
  explicit IsConnectedFn(std::shared_ptr<DiscordSession> s)
      : session(std::move(s)) {}
  int arity() override { return 0; }
  std::string name() override { return "isConnected"; }
  Value call(std::vector<Value>) override { return (bool)session->connected; }
};

struct CreateDiscordRPCFn : NinCallable {
  int arity() override { return 1; }
  std::string name() override { return "createDiscordRPC"; }

  Value call(std::vector<Value> args) override {
    if (!std::holds_alternative<std::string>(args[0]))
      throw std::runtime_error(
          "createDiscordRPC(): argument must be a string client ID.");

    auto session =
        std::make_shared<DiscordSession>(std::get<std::string>(args[0]));

    auto klass = std::make_shared<NinClass>("DiscordRPC");
    auto inst = std::make_shared<NinInstance>(klass);

    inst->fields["updatePresence"] =
        std::make_shared<UpdatePresenceFn>(session);
    inst->fields["clearPresence"] = std::make_shared<ClearPresenceFn>(session);
    inst->fields["stop"] = std::make_shared<StopFn>(session);
    inst->fields["isRunning"] = std::make_shared<IsRunningFn>(session);
    inst->fields["isConnected"] = std::make_shared<IsConnectedFn>(session);

    inst->fields["playing"] = 0.0;
    inst->fields["listening"] = 2.0;
    inst->fields["watching"] = 3.0;
    inst->fields["competing"] = 5.0;

    return inst;
  }
};

extern "C" CARROT_EXPORT void
carrot_module_init(std::unordered_map<std::string, Value> *out) {
  (*out)["createDiscordRPC"] = std::make_shared<CreateDiscordRPCFn>();
}
