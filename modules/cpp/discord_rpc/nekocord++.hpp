#pragma once

#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <limits>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace discord_rpc {

namespace detail {

#ifdef _WIN32

using Handle = HANDLE;

inline Handle invalid_handle() { return INVALID_HANDLE_VALUE; }

inline int process_id() {
  return static_cast<int>(::GetCurrentProcessId());
}

inline std::vector<std::string>
ipc_directories(const std::string &runtime_dir) {
  return {runtime_dir.empty() ? std::string("\\\\.\\pipe") : runtime_dir};
}

inline std::string ipc_path(const std::string &directory, int index) {
  return directory + "\\discord-ipc-" + std::to_string(index);
}

inline Handle open_ipc(const std::string &path) {
  return ::CreateFileA(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                       OPEN_EXISTING, 0, nullptr);
}

inline void close_ipc(Handle handle) { ::CloseHandle(handle); }

inline long write_ipc(Handle handle, const char *data, size_t size) {
  DWORD written = 0;
  if (!::WriteFile(handle, data, static_cast<DWORD>(size), &written, nullptr))
    return -1;
  return static_cast<long>(written);
}

inline long read_ipc(Handle handle, char *data, size_t size) {
  DWORD received = 0;
  if (!::ReadFile(handle, data, static_cast<DWORD>(size), &received, nullptr))
    return -1;
  return static_cast<long>(received);
}

inline int wait_ipc(Handle handle, int timeout_ms) {
  const ULONGLONG start = ::GetTickCount64();
  for (;;) {
    DWORD available = 0;
    if (!::PeekNamedPipe(handle, nullptr, 0, nullptr, &available, nullptr))
      return -1;
    if (available > 0)
      return 1;
    if (timeout_ms >= 0 &&
        ::GetTickCount64() - start >= static_cast<ULONGLONG>(timeout_ms))
      return 0;
    ::Sleep(1);
  }
}

#else

using Handle = int;

inline Handle invalid_handle() { return -1; }

inline int process_id() { return static_cast<int>(::getpid()); }

inline std::vector<std::string>
ipc_directories(const std::string &runtime_dir) {
  if (!runtime_dir.empty())
    return {runtime_dir};
  std::vector<std::string> directories;
  for (const char *name : {"XDG_RUNTIME_DIR", "TMPDIR", "TMP", "TEMP"}) {
    const char *value = std::getenv(name);
    if (value && *value)
      directories.emplace_back(value);
  }
  directories.emplace_back("/tmp");
  return directories;
}

inline std::string ipc_path(const std::string &directory, int index) {
  return directory + "/discord-ipc-" + std::to_string(index);
}

inline Handle open_ipc(const std::string &path) {
  sockaddr_un address{};
  if (path.size() >= sizeof(address.sun_path))
    return invalid_handle();

  const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
  if (fd < 0)
    return invalid_handle();

  address.sun_family = AF_UNIX;
  std::memcpy(address.sun_path, path.c_str(), path.size() + 1);

  if (::connect(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) !=
      0) {
    ::close(fd);
    return invalid_handle();
  }

#if defined(SO_NOSIGPIPE) && !defined(MSG_NOSIGNAL)
  int no_sigpipe = 1;
  ::setsockopt(fd, SOL_SOCKET, SO_NOSIGPIPE, &no_sigpipe, sizeof(no_sigpipe));
#endif
  return fd;
}

inline void close_ipc(Handle handle) { ::close(handle); }

inline long write_ipc(Handle handle, const char *data, size_t size) {
  ssize_t count;
  do {
#if defined(MSG_NOSIGNAL)
    count = ::send(handle, data, size, MSG_NOSIGNAL);
#else
    count = ::send(handle, data, size, 0);
#endif
  } while (count < 0 && errno == EINTR);
  return static_cast<long>(count);
}

inline long read_ipc(Handle handle, char *data, size_t size) {
  ssize_t count;
  do {
    count = ::recv(handle, data, size, 0);
  } while (count < 0 && errno == EINTR);
  return static_cast<long>(count);
}

inline int wait_ipc(Handle handle, int timeout_ms) {
  pollfd descriptor{};
  descriptor.fd = handle;
  descriptor.events = POLLIN;
  int result;
  do {
    result = ::poll(&descriptor, 1, timeout_ms);
  } while (result < 0 && errno == EINTR);
  if (result == 0)
    return 0;
  if (result < 0 || (descriptor.revents & (POLLERR | POLLHUP | POLLNVAL)))
    return -1;
  return (descriptor.revents & POLLIN) ? 1 : 0;
}

#endif

}

enum class ActivityType : int {
  Playing = 0,
  Listening = 2,
  Watching = 3,
  Competing = 5
};

enum class StatusDisplayType : int { Name = 0, State = 1, Details = 2 };

struct Button {
  std::string label;
  std::string url;
};

struct Timestamps {
  int64_t start = 0;
  int64_t end = 0;
};

struct Assets {
  std::string large_image;
  std::string large_text;
  std::string large_url;
  std::string small_image;
  std::string small_text;
  std::string small_url;
};

struct Party {
  std::string id;
  int current_size = 0;
  int max_size = 0;
};

struct Secrets {
  std::string join;
  std::string spectate;
  std::string match;
};

struct Activity {
  ActivityType type = ActivityType::Playing;
  StatusDisplayType status_display_type = StatusDisplayType::Name;
  std::string details;
  std::string details_url;
  std::string state;
  std::string state_url;
  Timestamps timestamps;
  Assets assets;
  Party party;
  Secrets secrets;
  std::vector<Button> buttons;
  bool instance = false;
};

struct Event {
  std::string name;
  std::string data;
};

class Client {
public:
  using EventHandler = std::function<void(const Event &)>;

  Client() = default;
  ~Client() { disconnect(); }

  Client(const Client &) = delete;
  Client &operator=(const Client &) = delete;

  Client(Client &&other) noexcept { move_from(std::move(other)); }
  Client &operator=(Client &&other) noexcept {
    if (this != &other) {
      disconnect();
      move_from(std::move(other));
    }
    return *this;
  }

  bool connect(const std::string &client_id,
               const std::string &runtime_dir = {}) {
    disconnect();
    if (client_id.empty())
      return fail("client_id cannot be empty");

    for (const auto &directory : detail::ipc_directories(runtime_dir)) {
      for (int i = 0; i < 10; ++i) {
        const detail::Handle handle =
            detail::open_ipc(detail::ipc_path(directory, i));
        if (handle == detail::invalid_handle())
          continue;

        handle_ = handle;
        client_id_ = client_id;
        const std::string handshake =
            "{\"v\":1,\"client_id\":" + json_quote(client_id) + "}";
        if (!send_frame(0, handshake)) {
          disconnect();
          continue;
        }

        uint32_t opcode = 0;
        std::string payload;
        if (read_frame(opcode, payload) && opcode == 1 &&
            json_string_field(payload, "evt") == "READY") {
          last_error_.clear();
          return true;
        }
        disconnect();
      }
    }
    return fail(
        "could not connect to Discord IPC, is the desktop client running?");
  }

  void disconnect() {
    if (handle_ != detail::invalid_handle()) {
      detail::close_ipc(handle_);
      handle_ = detail::invalid_handle();
    }
    client_id_.clear();
  }

  bool connected() const { return handle_ != detail::invalid_handle(); }
  const std::string &last_error() const { return last_error_; }
  void set_event_handler(EventHandler handler) {
    event_handler_ = std::move(handler);
  }

  static bool valid_activity(const Activity &a) {
    const int type = static_cast<int>(a.type);
    const int display = static_cast<int>(a.status_display_type);
    if (type != 0 && type != 2 && type != 3 && type != 5)
      return false;
    if (display < 0 || display > 2)
      return false;
    if (a.buttons.size() > 2)
      return false;
    for (const auto &button : a.buttons) {
      if (button.label.empty() || button.label.size() > 32 ||
          button.url.empty() || button.url.size() > 512 ||
          (button.url.compare(0, 7, "http://") != 0 &&
           button.url.compare(0, 8, "https://") != 0))
        return false;
    }
    if ((!a.party.id.empty() || a.party.current_size != 0 ||
         a.party.max_size != 0) &&
        (a.party.id.empty() || a.party.current_size < 0 ||
         a.party.max_size < 1 || a.party.current_size > a.party.max_size))
      return false;
    return true;
  }

  bool set_activity(const Activity &activity, int pid = 0) {
    if (!connected())
      return fail("not connected");
    if (!valid_activity(activity))
      return fail("invalid activity");
    if (pid <= 0)
      pid = detail::process_id();
    const std::string body = "{\"pid\":" + std::to_string(pid) +
                             ",\"activity\":" + serialize_activity(activity) +
                             "}";
    return request("SET_ACTIVITY", body);
  }

  bool clear_activity(int pid = 0) {
    if (!connected())
      return fail("not connected");
    if (pid <= 0)
      pid = detail::process_id();
    return request("SET_ACTIVITY",
                   "{\"pid\":" + std::to_string(pid) + ",\"activity\":null}");
  }

  bool subscribe(const std::string &event_name) {
    if (event_name.empty())
      return fail("event name cannot be empty");
    return request("SUBSCRIBE", "{\"evt\":" + json_quote(event_name) + "}");
  }

  bool unsubscribe(const std::string &event_name) {
    if (event_name.empty())
      return fail("event name cannot be empty");
    return request("UNSUBSCRIBE", "{\"evt\":" + json_quote(event_name) + "}");
  }

  bool subscribe_activity_events() {
    return subscribe("ACTIVITY_JOIN") && subscribe("ACTIVITY_SPECTATE") &&
           subscribe("ACTIVITY_JOIN_REQUEST");
  }

  bool accept_join_request(const std::string &user_id) {
    if (user_id.empty())
      return fail("user_id cannot be empty");
    return request("SEND_ACTIVITY_JOIN_INVITE",
                   "{\"user_id\":" + json_quote(user_id) + "}");
  }

  bool reject_join_request(const std::string &user_id) {
    if (user_id.empty())
      return fail("user_id cannot be empty");
    return request("CLOSE_ACTIVITY_REQUEST",
                   "{\"user_id\":" + json_quote(user_id) + "}");
  }

  bool poll_events(int timeout_ms = 0) {
    if (!connected())
      return fail("not connected");
    const int ready = detail::wait_ipc(handle_, timeout_ms);
    if (ready == 0)
      return true;
    if (ready < 0) {
      disconnect();
      return fail("Discord IPC connection was closed");
    }
    uint32_t opcode = 0;
    std::string payload;
    if (!read_frame(opcode, payload)) {
      disconnect();
      return fail("failed to read Discord IPC frame");
    }
    if (opcode == 2) {
      disconnect();
      return fail("Discord closed the IPC connection");
    }
    if (opcode == 1)
      dispatch_event(payload);
    return true;
  }

private:
  detail::Handle handle_ = detail::invalid_handle();
  uint64_t nonce_ = 0;
  std::string client_id_;
  std::string last_error_;
  EventHandler event_handler_;

  void move_from(Client &&other) {
    handle_ = other.handle_;
    nonce_ = other.nonce_;
    client_id_ = std::move(other.client_id_);
    last_error_ = std::move(other.last_error_);
    event_handler_ = std::move(other.event_handler_);
    other.handle_ = detail::invalid_handle();
  }

  bool fail(const std::string &message) {
    last_error_ = message;
    return false;
  }

  static std::string json_quote(const std::string &value) {
    static const char hex[] = "0123456789abcdef";
    std::string out;
    out.reserve(value.size() + 2);
    out.push_back('"');
    for (unsigned char c : value) {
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
          out += "\\u00";
          out.push_back(hex[(c >> 4) & 0x0f]);
          out.push_back(hex[c & 0x0f]);
        } else {
          out.push_back(static_cast<char>(c));
        }
      }
    }
    out.push_back('"');
    return out;
  }

  static void add_string(std::string &out, const char *key,
                         const std::string &value, bool &comma) {
    if (value.empty())
      return;
    if (comma)
      out.push_back(',');
    out += json_quote(key) + ":" + json_quote(value);
    comma = true;
  }

  static std::string serialize_activity(const Activity &a) {
    std::string out = "{\"type\":" + std::to_string(static_cast<int>(a.type));
    if (a.status_display_type != StatusDisplayType::Name)
      out += ",\"status_display_type\":" +
             std::to_string(static_cast<int>(a.status_display_type));
    bool comma = true;
    add_string(out, "details", a.details, comma);
    add_string(out, "details_url", a.details_url, comma);
    add_string(out, "state", a.state, comma);
    add_string(out, "state_url", a.state_url, comma);

    if (a.timestamps.start > 0 || a.timestamps.end > 0) {
      out += ",\"timestamps\":{";
      bool inner = false;
      if (a.timestamps.start > 0) {
        out += "\"start\":" + std::to_string(a.timestamps.start);
        inner = true;
      }
      if (a.timestamps.end > 0) {
        if (inner)
          out.push_back(',');
        out += "\"end\":" + std::to_string(a.timestamps.end);
      }
      out.push_back('}');
    }

    if (!a.assets.large_image.empty() || !a.assets.large_text.empty() ||
        !a.assets.large_url.empty() || !a.assets.small_image.empty() ||
        !a.assets.small_text.empty() || !a.assets.small_url.empty()) {
      out += ",\"assets\":{";
      bool asset_comma = false;
      add_string(out, "large_image", a.assets.large_image, asset_comma);
      add_string(out, "large_text", a.assets.large_text, asset_comma);
      add_string(out, "large_url", a.assets.large_url, asset_comma);
      add_string(out, "small_image", a.assets.small_image, asset_comma);
      add_string(out, "small_text", a.assets.small_text, asset_comma);
      add_string(out, "small_url", a.assets.small_url, asset_comma);
      out.push_back('}');
    }

    if (!a.party.id.empty()) {
      out += ",\"party\":{\"id\":" + json_quote(a.party.id) + ",\"size\":[" +
             std::to_string(a.party.current_size) + "," +
             std::to_string(a.party.max_size) + "]}";
    }

    if (!a.secrets.join.empty() || !a.secrets.spectate.empty() ||
        !a.secrets.match.empty()) {
      out += ",\"secrets\":{";
      bool secret_comma = false;
      add_string(out, "join", a.secrets.join, secret_comma);
      add_string(out, "spectate", a.secrets.spectate, secret_comma);
      add_string(out, "match", a.secrets.match, secret_comma);
      out.push_back('}');
    }

    if (!a.buttons.empty()) {
      out += ",\"buttons\":[";
      for (size_t i = 0; i < a.buttons.size(); ++i) {
        if (i)
          out.push_back(',');
        out += "{\"label\":" + json_quote(a.buttons[i].label) +
               ",\"url\":" + json_quote(a.buttons[i].url) + "}";
      }
      out.push_back(']');
    }
    if (a.instance)
      out += ",\"instance\":true";
    out.push_back('}');
    return out;
  }

  bool send_all(const void *data, size_t size) {
    const char *bytes = static_cast<const char *>(data);
    size_t sent = 0;
    while (sent < size) {
      const long count =
          detail::write_ipc(handle_, bytes + sent, size - sent);
      if (count <= 0)
        return false;
      sent += static_cast<size_t>(count);
    }
    return true;
  }

  bool read_all(void *data, size_t size) {
    char *bytes = static_cast<char *>(data);
    size_t received = 0;
    while (received < size) {
      const long count =
          detail::read_ipc(handle_, bytes + received, size - received);
      if (count <= 0)
        return false;
      received += static_cast<size_t>(count);
    }
    return true;
  }

  bool send_frame(uint32_t opcode, const std::string &payload) {
    if (!connected() || payload.size() > 16u * 1024u * 1024u ||
        payload.size() > std::numeric_limits<uint32_t>::max())
      return false;
    const uint32_t length = static_cast<uint32_t>(payload.size());
    unsigned char header[8] = {static_cast<unsigned char>(opcode),
                               static_cast<unsigned char>(opcode >> 8),
                               static_cast<unsigned char>(opcode >> 16),
                               static_cast<unsigned char>(opcode >> 24),
                               static_cast<unsigned char>(length),
                               static_cast<unsigned char>(length >> 8),
                               static_cast<unsigned char>(length >> 16),
                               static_cast<unsigned char>(length >> 24)};
    return send_all(header, sizeof(header)) &&
           send_all(payload.data(), payload.size());
  }

  bool read_frame(uint32_t &opcode, std::string &payload) {
    unsigned char header[8]{};
    if (!read_all(header, sizeof(header)))
      return false;
    opcode = static_cast<uint32_t>(header[0]) |
             (static_cast<uint32_t>(header[1]) << 8) |
             (static_cast<uint32_t>(header[2]) << 16) |
             (static_cast<uint32_t>(header[3]) << 24);
    const uint32_t length = static_cast<uint32_t>(header[4]) |
                            (static_cast<uint32_t>(header[5]) << 8) |
                            (static_cast<uint32_t>(header[6]) << 16) |
                            (static_cast<uint32_t>(header[7]) << 24);
    if (length > 16u * 1024u * 1024u)
      return false;
    payload.resize(length);
    return length == 0 || read_all(&payload[0], length);
  }

  static size_t skip_space(const std::string &s, size_t p) {
    while (p < s.size() &&
           (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t'))
      ++p;
    return p;
  }

  static bool parse_json_string(const std::string &s, size_t &p,
                                std::string &value) {
    if (p >= s.size() || s[p] != '"')
      return false;
    ++p;
    value.clear();
    while (p < s.size()) {
      const char c = s[p++];
      if (c == '"')
        return true;
      if (c != '\\') {
        value.push_back(c);
        continue;
      }
      if (p >= s.size())
        return false;
      const char escaped = s[p++];
      switch (escaped) {
      case '"':
        value.push_back('"');
        break;
      case '\\':
        value.push_back('\\');
        break;
      case '/':
        value.push_back('/');
        break;
      case 'b':
        value.push_back('\b');
        break;
      case 'f':
        value.push_back('\f');
        break;
      case 'n':
        value.push_back('\n');
        break;
      case 'r':
        value.push_back('\r');
        break;
      case 't':
        value.push_back('\t');
        break;
      case 'u':
        if (p + 4 > s.size())
          return false;
        p += 4;
        value.push_back('?');
        break;
      default:
        return false;
      }
    }
    return false;
  }

  static size_t skip_value(const std::string &s, size_t p) {
    p = skip_space(s, p);
    if (p >= s.size())
      return std::string::npos;
    if (s[p] == '"') {
      std::string ignored;
      return parse_json_string(s, p, ignored) ? p : std::string::npos;
    }
    if (s[p] == '{' || s[p] == '[') {
      const char open = s[p];
      const char close = open == '{' ? '}' : ']';
      ++p;
      while (true) {
        p = skip_space(s, p);
        if (p >= s.size())
          return std::string::npos;
        if (s[p] == close)
          return p + 1;
        if (s[p] == ',' || s[p] == ':') {
          ++p;
          continue;
        }
        const size_t next = skip_value(s, p);
        if (next == std::string::npos || next <= p)
          return std::string::npos;
        p = next;
      }
    }
    while (p < s.size() && s[p] != ',' && s[p] != '}' && s[p] != ']' &&
           s[p] != ' ' && s[p] != '\n' && s[p] != '\r' && s[p] != '\t')
      ++p;
    return p;
  }

  static std::string json_string_field(const std::string &json,
                                       const std::string &key) {
    size_t p = skip_space(json, 0);
    if (p >= json.size() || json[p] != '{')
      return {};
    ++p;
    while (p < json.size()) {
      p = skip_space(json, p);
      if (p >= json.size() || json[p] == '}')
        break;
      std::string name;
      if (!parse_json_string(json, p, name))
        return {};
      p = skip_space(json, p);
      if (p >= json.size() || json[p++] != ':')
        return {};
      p = skip_space(json, p);
      if (name == key && p < json.size() && json[p] == '"') {
        std::string value;
        return parse_json_string(json, p, value) ? value : std::string{};
      }
      const size_t next = skip_value(json, p);
      if (next == std::string::npos)
        return {};
      p = skip_space(json, next);
      if (p < json.size() && json[p] == ',')
        ++p;
    }
    return {};
  }

  static std::string json_raw_field(const std::string &json,
                                    const std::string &key) {
    size_t p = skip_space(json, 0);
    if (p >= json.size() || json[p] != '{')
      return "null";
    ++p;
    while (p < json.size()) {
      p = skip_space(json, p);
      if (p >= json.size() || json[p] == '}')
        break;
      std::string name;
      if (!parse_json_string(json, p, name))
        return "null";
      p = skip_space(json, p);
      if (p >= json.size() || json[p++] != ':')
        return "null";
      p = skip_space(json, p);
      const size_t end = skip_value(json, p);
      if (end == std::string::npos)
        return "null";
      if (name == key)
        return json.substr(p, end - p);
      p = skip_space(json, end);
      if (p < json.size() && json[p] == ',')
        ++p;
    }
    return "null";
  }

  void dispatch_event(const std::string &payload) {
    if (!event_handler_)
      return;
    Event event;
    event.name = json_string_field(payload, "evt");
    event.data = json_raw_field(payload, "data");
    if (!event.name.empty() && event.name != "READY" && event.name != "ERROR")
      event_handler_(event);
  }

  bool request(const std::string &command, const std::string &args) {
    const std::string nonce = std::to_string(++nonce_);
    const std::string payload = "{\"cmd\":" + json_quote(command) +
                                ",\"args\":" + args +
                                ",\"nonce\":" + json_quote(nonce) + "}";
    if (!send_frame(1, payload)) {
      disconnect();
      return fail("failed to send RPC command");
    }

    for (;;) {
      uint32_t opcode = 0;
      std::string response;
      if (!read_frame(opcode, response)) {
        disconnect();
        return fail("failed to read RPC response");
      }
      if (opcode == 2) {
        disconnect();
        return fail("Discord closed the IPC connection");
      }
      if (opcode != 1)
        continue;

      const std::string response_nonce = json_string_field(response, "nonce");
      const std::string event_name = json_string_field(response, "evt");
      if (response_nonce == nonce) {
        if (event_name == "ERROR") {
          const std::string data = json_raw_field(response, "data");
          const std::string message = json_string_field(data, "message");
          return fail(message.empty() ? "Discord returned an RPC error"
                                      : message);
        }
        last_error_.clear();
        return true;
      }
      dispatch_event(response);
    }
  }
};

} // namespace discord_rpc
