// OpenRGB SDK v6. The service owns device drivers and the client only uses
// transient lighting and mode updates on the local machine.
#include "lightsync_rgb.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <charconv>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <fcntl.h>
#include <mutex>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <optional>
#include <poll.h>
#include <span>
#include <string>
#include <string_view>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>
#include <vector>

namespace lightsync_rgb {
namespace {
using Clock = std::chrono::steady_clock;
using namespace std::chrono_literals;
using Bytes = std::vector<uint8_t>;

constexpr uint32_t kProtocol = 6;
constexpr uint32_t kCount = 0, kDevice = 1, kVersion = 40, kName = 50, kClientFlags = 52;
constexpr uint32_t kDeviceList = 100, kLeds = 1050, kMode = 1101;
constexpr uint32_t kAck = 10, kInvalidDevice = 4;
constexpr uint32_t kPerLedMode = 1u << 5;
constexpr uint32_t kKeyboard = 5, kKeypad = 18;
constexpr uint32_t kMaxLeds = 4096;

void Put(Bytes& bytes, uint32_t value, unsigned size = 4) {
  for (unsigned i = 0; i < size; ++i) bytes.push_back(uint8_t(value >> (8 * i)));
}

class Reader {
 public:
  explicit Reader(std::span<const uint8_t> bytes) : bytes_(bytes) {}

  std::span<const uint8_t> Take(size_t size) {
    if (size > bytes_.size() - pos_) throw Invalid{};
    auto result = bytes_.subspan(pos_, size);
    pos_ += size;
    return result;
  }

  uint32_t Int(unsigned size = 4) {
    const auto data = Take(size);
    uint32_t result = 0;
    for (unsigned i = 0; i < size; ++i) result |= uint32_t(data[i]) << (8 * i);
    return result;
  }

  std::string String() {
    const auto chars = Take(Int(2));
    if (chars.empty() || chars.back() != 0) throw Invalid{};
    return {reinterpret_cast<const char*>(chars.data()), chars.size() - 1};
  }

  size_t Position() const { return pos_; }
  bool Done() const { return pos_ == bytes_.size(); }
  struct Invalid {};

 private:
  std::span<const uint8_t> bytes_;
  size_t pos_ = 0;
};

uint16_t Port() {
  const char* env = std::getenv("GTAIV_OPENRGB_PORT");
  if (!env) return 6742;
  std::string_view text(env);
  uint16_t port = 0;
  const auto parsed = std::from_chars(text.data(), text.data() + text.size(), port);
  return parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size() && port ? port : 6742;
}

class Connection {
 public:
  ~Connection() { Close(); }
  Connection() = default;
  Connection(const Connection&) = delete;
  Connection& operator=(const Connection&) = delete;

  bool Open() {
    fd_ = socket(AF_INET, SOCK_STREAM, 0);
    if (fd_ < 0) return false;
    int yes = 1;
    if (fcntl(fd_, F_SETFD, FD_CLOEXEC) < 0 || fcntl(fd_, F_SETFL, O_NONBLOCK) < 0 ||
        setsockopt(fd_, SOL_SOCKET, SO_NOSIGPIPE, &yes, sizeof yes) < 0 ||
        setsockopt(fd_, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof yes) < 0) {
      Close();
      return false;
    }
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(Port());
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (connect(fd_, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0) return true;
    if (errno == EINPROGRESS && Ready(POLLOUT, Clock::now() + 250ms)) {
      int error = 0;
      socklen_t length = sizeof error;
      if (getsockopt(fd_, SOL_SOCKET, SO_ERROR, &error, &length) == 0 && !error) return true;
    }
    Close();
    return false;
  }

  void Close() {
    if (fd_ >= 0) close(fd_);
    fd_ = -1;
  }
  bool Connected() const { return fd_ >= 0; }

  bool HasInput() const {
    pollfd request{fd_, POLLIN, 0};
    return poll(&request, 1, 0) > 0;
  }

  bool Read(std::span<uint8_t> bytes, Clock::time_point deadline) const {
    while (!bytes.empty() && Ready(POLLIN, deadline)) {
      const ssize_t size = recv(fd_, bytes.data(), bytes.size(), 0);
      if (size > 0) bytes = bytes.subspan(size_t(size));
      else if (size == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) return false;
    }
    return bytes.empty();
  }

  bool Write(std::span<const uint8_t> bytes, Clock::time_point deadline) const {
    while (!bytes.empty() && Ready(POLLOUT, deadline)) {
      const ssize_t size = send(fd_, bytes.data(), bytes.size(), 0);
      if (size > 0) bytes = bytes.subspan(size_t(size));
      else if (size == 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) return false;
    }
    return bytes.empty();
  }

 private:
  bool Ready(short events, Clock::time_point deadline) const {
    for (;;) {
      const auto remaining = std::chrono::ceil<std::chrono::milliseconds>(deadline - Clock::now());
      if (remaining.count() <= 0) return false;
      pollfd request{fd_, events, 0};
      const int result = poll(&request, 1, int(remaining.count()));
      if (result >= 0 || errno != EINTR) return result > 0 && (request.revents & events);
    }
  }
  int fd_ = -1;
};

constexpr uint32_t Rgb(int r, int g, int b) { return uint32_t(r | (g << 8) | (b << 16)); }

uint32_t Blend(uint32_t a, uint32_t b, int mix) {
  const auto channel = [&](unsigned shift) {
    return (int((a >> shift) & 255) * (255 - mix) + int((b >> shift) & 255) * mix) / 255;
  };
  return Rgb(channel(0), channel(8), channel(16));
}

enum class KeyKind { Ambient, Function, Health, Ammo };

struct Led {
  KeyKind kind = KeyKind::Ambient;
  int key = 0;
  int column = -1;  // 0 to 255 across a keyboard that supplies a matrix
};

std::string Normalize(std::string_view name) {
  std::string text;
  for (const char ch : name) {
    if (ch != ' ' && ch != '\t') text += ch >= 'a' && ch <= 'z' ? char(ch - 'a' + 'A') : ch;
  }
  if (text.starts_with("KEY:")) text.erase(0, 4);
  return text;
}

void Identify(Led& led, std::string_view name) {
  if (led.kind != KeyKind::Ambient) return;
  const std::string key = Normalize(name);
  constexpr std::array<std::string_view, 13> ammo{"`", "1", "2", "3", "4", "5", "6",
                                                     "7", "8", "9", "0", "-", "="};
  if (key == "~" || key == "GRAVE" || key == "TILDE") {
    led.kind = KeyKind::Ammo;
    return;
  }
  if (const auto it = std::ranges::find(ammo, key); it != ammo.end()) {
    led.kind = KeyKind::Ammo;
    led.key = int(it - ammo.begin());
    return;
  }
  if (key.size() < 2 || (key[0] != 'F' && key[0] != 'G')) return;
  int index = 0;
  const auto parsed = std::from_chars(key.data() + 1, key.data() + key.size(), index);
  if (parsed.ec != std::errc{} || parsed.ptr != key.data() + key.size() || index < 1) return;
  if (key[0] == 'F' && index <= 12) {
    led.kind = KeyKind::Function;
    led.key = index;
  } else if (key[0] == 'G' && index <= 5) {
    led.kind = KeyKind::Health;
    led.key = index - 1;
  }
}

void ReadMatrix(Reader& zone, std::vector<int>& columns, uint32_t count) {
  const auto bytes = zone.Take(zone.Int(2));
  if (bytes.empty()) return;
  Reader matrix(bytes);
  const uint32_t height = matrix.Int(), width = matrix.Int();
  const size_t entries = (bytes.size() - 8) / 4;
  if (!width || uint64_t(height) * width != entries) throw Reader::Invalid{};
  const size_t offset = columns.size() - count;
  for (size_t i = 0; i < entries; ++i) {
    const uint32_t id = matrix.Int();
    if (id < count) columns[offset + id] = int(255 * (i % width) / std::max(1u, width - 1));
  }
  if (!matrix.Done()) throw Reader::Invalid{};
}

struct ModeData {
  size_t index = 0;
  Bytes packet;
};

ModeData ReadMode(Reader& data, std::span<const uint8_t> bytes, size_t index,
                  std::string& name, uint32_t& flags) {
  const auto start = data.Position();
  name = data.String();
  flags = data.Int();
  data.Take(40);  // speed, brightness, color ranges, direction and color mode
  data.Take(4 * data.Int(2));
  const auto encoded = bytes.subspan(start, data.Position() - start);
  ModeData result;
  result.index = index;
  Put(result.packet, uint32_t(8 + encoded.size()));
  Put(result.packet, uint32_t(index));
  result.packet.insert(result.packet.end(), encoded.begin(), encoded.end());
  return result;
}

struct Device {
  uint32_t id = 0;
  bool keyboard = false;
  std::string identity;
  ModeData initial_mode, direct_mode;
  std::vector<Led> leds;
  std::vector<uint32_t> initial_colors, sent;
  bool changed = false;
};

bool Logitech(std::string_view vendor, std::string_view name) {
  const auto is_logitech = [](std::string_view str) {
    return str == "LOGITECH" || str.starts_with("LOGITECHG");
  };
  return is_logitech(Normalize(vendor)) || (vendor.empty() && Normalize(name).starts_with("LOGITECH"));
}

std::optional<Device> ParseDevice(uint32_t id, std::span<const uint8_t> bytes) {
  Reader data(bytes);
  if (data.Int() != bytes.size()) throw Reader::Invalid{};
  const uint32_t type = data.Int();
  const auto name = data.String(), vendor = data.String();
  if (!Logitech(vendor, name) || !((type >= 5 && type <= 10) || type == 12 || type == kKeypad)) return {};
  Device device;
  device.id = id;
  device.keyboard = type == kKeyboard || type == kKeypad;
  data.String();  // description
  data.String();  // firmware version
  const auto serial = data.String(), location = data.String();
  device.identity = name + "\n" + vendor + "\n" + serial + "\n" + location;
  const uint32_t modes = data.Int(2), active = data.Int();
  for (uint32_t i = 0; i < modes; ++i) {
    std::string mode_name;
    uint32_t flags;
    auto mode = ReadMode(data, bytes, i, mode_name, flags);
    if (i == active) device.initial_mode = mode;
    if (Normalize(mode_name) == "DIRECT" && (flags & kPerLedMode)) device.direct_mode = std::move(mode);
  }
  if (device.initial_mode.packet.empty() || device.direct_mode.packet.empty()) return {};

  const uint32_t zones = data.Int(2);
  std::vector<int> columns;
  for (uint32_t i = 0; i < zones; ++i) {
    data.String();
    data.Take(12);  // type, minimum and maximum
    const auto count = data.Int();
    if (count > kMaxLeds - columns.size()) throw Reader::Invalid{};
    columns.resize(columns.size() + count, -1);
    ReadMatrix(data, columns, count);
    const uint32_t segments = data.Int(2);
    for (uint32_t j = 0; j < segments; ++j) {
      data.String();
      data.Take(12);
      data.Take(data.Int(2));  // segment matrix
      data.Take(4);            // segment flags
    }
    data.Take(8);              // zone flags and active mode
    const uint32_t zone_modes = data.Int(2);
    // This client takes a controller-wide snapshot and only uses devices
    // with a controller-wide mode to restore.
    if (zone_modes) return {};
    data.String();
  }
  const uint32_t leds = data.Int(2);
  if (!leds || leds > kMaxLeds) return {};
  device.leds.resize(leds);
  for (uint32_t i = 0; i < leds; ++i) {
    const auto key = data.String();
    if (device.keyboard) Identify(device.leds[i], key);
    if (i < columns.size()) device.leds[i].column = columns[i];
  }
  if (data.Int(2) != leds) return {};
  for (uint32_t i = 0; i < leds; ++i) device.initial_colors.push_back(data.Int());
  const uint32_t names = data.Int(2);
  for (uint32_t i = 0; i < names; ++i) {
    const auto key = data.String();
    if (device.keyboard && i < leds) Identify(device.leds[i], key);
  }
  data.Take(4);  // controller flags
  data.String(); // display name
  data.Take(data.Int());  // device-specific configuration
  if (!data.Done()) throw Reader::Invalid{};
  return device;
}

uint32_t Color(const State& state, const Led& led, bool keyboard, uint64_t ms) {
  const bool emergency = state.wanted > 0 || state.siren;
  constexpr uint32_t red = Rgb(255, 0, 0), blue = Rgb(0, 0, 255), white = Rgb(255, 255, 255);
  if (emergency && !keyboard) {
    const uint32_t color = (ms / 400) % 2 ? red : blue;
    const int step = int(ms % 400);
    return Blend(0, color, 255 * (200 - std::abs(200 - step)) / 200);
  }
  if (emergency && led.kind == KeyKind::Function) {
    if (led.key >= 5 && led.key <= 8) return white;
    constexpr std::array<uint64_t, 7> duration{1200, 1600, 1400, 1200, 1000, 800, 800};
    const auto period = duration[std::clamp(state.wanted, 0, 6)];
    const int progress = int(510 * (ms % period) / period);
    const int mix = 255 - std::abs(255 - progress);
    return led.key <= 4 ? Blend(blue, red, mix) : Blend(red, blue, mix);
  }
  if (led.kind == KeyKind::Health && state.health >= 0) {
    if (state.health <= led.key * 20) return 0;
    if (led.key == 0 && state.health < 20) return (ms / 400) % 2 ? red : 0;
    if (state.episode == 1) return Rgb(150, 156, 156);
    if (state.episode == 2) return Rgb(219, 219, 222);
    return state.vice_city ? Rgb(247, 56, 191) : Rgb(87, 125, 89);
  }
  if (led.kind == KeyKind::Ammo && state.ammo >= 0)
    return state.ammo * 13 > led.key * 100 ? white : Rgb(26, 26, 26);
  if (state.episode == 1) return Rgb(115, 13, 15);
  if (state.episode == 2) {
    if (!keyboard || led.column < 0) return Rgb(130, 66, 148);
    constexpr auto cyan = Rgb(40, 163, 207), purple = Rgb(185, 38, 126), gold = Rgb(226, 176, 86);
    return led.column < 128 ? Blend(cyan, purple, led.column * 2)
                            : Blend(purple, gold, (led.column - 128) * 2 + 1);
  }
  return state.vice_city ? Rgb(252, 105, 250) : Rgb(240, 161, 0);
}

Bytes EncodeColors(std::span<const uint32_t> colors) {
  Bytes data;
  data.reserve(6 + 4 * colors.size());
  Put(data, uint32_t(6 + 4 * colors.size()));
  Put(data, uint32_t(colors.size()), 2);
  for (const uint32_t color : colors) Put(data, color);
  return data;
}

struct Packet {
  uint32_t type, device;
  Bytes data;
};

class Client {
 public:
  bool Connected() const { return connection_.Connected(); }

  bool Connect() {
    if (!connection_.Open()) return false;
    const auto deadline = Clock::now() + 1s;
    const Bytes version{kProtocol, 0, 0, 0};
    const auto server = Request(kVersion, 0, version, deadline);
    constexpr std::string_view name = "Liberty Pro Max";
    Bytes name_bytes(name.begin(), name.end());
    name_bytes.push_back(0);
    const Bytes flags{1, 0, 0, 0};  // RGBController client
    return server && server->data.size() == 4 && Reader(server->data).Int() >= kProtocol &&
           Send(kClientFlags, 0, flags, deadline) && Send(kName, 0, name_bytes, deadline) &&
           Discover(deadline);
  }

  bool Update(const State& state) {
    const auto read_deadline = Clock::now() + 200ms;
    // Stable v6 IDs stay valid when a different controller is unplugged.
    for (int i = 0; i < 32 && connection_.HasInput(); ++i) {
      const auto packet = Receive(read_deadline);
      if (!packet) return false;
      if (packet->type == kDeviceList) discover_ = true;
    }
    if (discover_ && !Discover(Clock::now() + 1s)) return false;
    const auto now = Clock::now(), deadline = now + 250ms;
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count();
    for (auto& device : devices_) {
      std::vector<uint32_t> colors;
      colors.reserve(device.leds.size());
      for (const Led& led : device.leds) colors.push_back(Color(state, led, device.keyboard, uint64_t(ms)));
      if (colors == device.sent) continue;
      if (!device.changed) {
        device.changed = true;
        if (device.direct_mode.index != device.initial_mode.index) {
          const auto status = WriteUpdate(kMode, device.id, device.direct_mode.packet, deadline);
          if (status == kInvalidDevice) continue;
          if (status != 0) return false;
        }
      }
      const auto status = WriteUpdate(kLeds, device.id, EncodeColors(colors), deadline);
      if (status == kInvalidDevice) continue;
      if (status != 0) return false;
      device.sent = std::move(colors);
    }
    return true;
  }

  void Close() {
    if (Connected()) {
      const auto deadline = Clock::now() + 500ms;
      for (const auto& device : devices_) {
        if (!device.changed) continue;
        // The SDK sends its acknowledgement after executing the update.
        // Keep the connection open until the restoration is processed.
        const auto colors = WriteUpdate(kLeds, device.id, EncodeColors(device.initial_colors), deadline);
        if (colors != kInvalidDevice && device.direct_mode.index != device.initial_mode.index)
          WriteUpdate(kMode, device.id, device.initial_mode.packet, deadline);
      }
    }
    connection_.Close();
    devices_.clear();
    discover_ = false;
  }

 private:
  bool Send(uint32_t type, uint32_t device, std::span<const uint8_t> data, Clock::time_point deadline) {
    Bytes packet{'O', 'R', 'G', 'B'};
    Put(packet, device);
    Put(packet, type);
    Put(packet, uint32_t(data.size()));
    packet.insert(packet.end(), data.begin(), data.end());
    return connection_.Write(packet, deadline);
  }

  std::optional<Packet> Receive(Clock::time_point deadline) {
    std::array<uint8_t, 16> header{};
    if (!connection_.Read(header, deadline) || header[0] != 'O' || header[1] != 'R' ||
        header[2] != 'G' || header[3] != 'B') return {};
    Reader data(std::span<const uint8_t>(header).subspan(4));
    const uint32_t device = data.Int(), type = data.Int(), size = data.Int();
    if (size > (1u << 20)) return {};
    Packet packet{type, device, Bytes(size)};
    if (!connection_.Read(packet.data, deadline)) return {};
    return packet;
  }

  std::optional<Packet> Request(uint32_t type, uint32_t device, std::span<const uint8_t> data,
                                Clock::time_point deadline) {
    if (!Send(type, device, data, deadline)) return {};
    while (const auto packet = Receive(deadline)) {
      if (packet->type == type && packet->device == device) return packet;
      if (packet->type == kDeviceList) discover_ = true;
    }
    return {};
  }

  std::optional<uint32_t> WriteUpdate(uint32_t type, uint32_t device, std::span<const uint8_t> data,
                                      Clock::time_point deadline) {
    if (!Send(type, device, data, deadline)) return {};
    while (const auto reply = Receive(deadline)) {
      if (reply->type == kDeviceList) discover_ = true;
      if (reply->type != kAck || reply->device != device || reply->data.size() != 8) continue;
      Reader ack(reply->data);
      if (ack.Int() != type) continue;
      const auto status = ack.Int();
      if (status == kInvalidDevice) discover_ = true;
      return status;
    }
    return {};
  }

  bool Discover(Clock::time_point deadline) {
    discover_ = false;
    const auto response = Request(kCount, 0, {}, deadline);
    if (!response || response->data.size() < 4) return false;
    Reader list(response->data);
    const uint32_t count = list.Int();
    if (count > 128 || response->data.size() != 4 + 4 * count) return false;
    std::vector<Device> found;
    for (uint32_t i = 0; i < count; ++i) {
      const uint32_t id = list.Int();
      const Bytes version{kProtocol, 0, 0, 0};
      const auto reply = Request(kDevice, id, version, deadline);
      if (!reply) return false;
      try {
        auto available = ParseDevice(id, reply->data);
        if (!available) continue;
        const auto prior = std::ranges::find_if(devices_, [&](const Device& device) {
          return device.id == id && device.identity == available->identity &&
                 device.leds.size() == available->leds.size();
        });
        if (prior != devices_.end()) found.push_back(*prior);
        else found.push_back(std::move(*available));
      } catch (const Reader::Invalid&) {
        // A malformed description is not a controller we can restore.
      }
    }
    devices_ = std::move(found);
    return true;
  }

  Connection connection_;
  std::vector<Device> devices_;
  bool discover_ = false;
};

class Feed {
 public:
  ~Feed() { Stop(); }

  void Submit(bool enabled, State state) {
    const std::lock_guard lock(mutex_);
    if (stop_) return;
    enabled_ = enabled;
    state_ = state;
    if (enabled && !worker_.joinable()) worker_ = std::thread([this] { Run(); });
    wake_.notify_one();
  }

  void Stop() {
    std::thread worker;
    {
      const std::lock_guard lock(mutex_);
      stop_ = true;
      worker = std::move(worker_);
    }
    wake_.notify_one();
    if (worker.joinable()) worker.join();
  }

 private:
  void Run() {
    Client client;
    auto retry = Clock::time_point{};
    std::unique_lock lock(mutex_);
    while (!stop_) {
      const State state = state_;
      const bool enabled = enabled_;
      lock.unlock();
      if (!enabled) {
        client.Close();
        retry = {};
      } else {
        if (!client.Connected() && Clock::now() >= retry && !client.Connect()) {
          client.Close();
          retry = Clock::now() + 1s;
        }
        if (client.Connected() && !client.Update(state)) {
          client.Close();
          retry = Clock::now() + 1s;
        }
      }
      lock.lock();
      if (!enabled) wake_.wait(lock, [&] { return stop_ || enabled_; });
      else wake_.wait_for(lock, 50ms, [&] { return stop_ || !enabled_; });
    }
    lock.unlock();
    client.Close();
  }

  std::mutex mutex_;
  std::condition_variable wake_;
  State state_;
  bool enabled_ = false, stop_ = false;
  std::thread worker_;
};

Feed& CurrentFeed() {
  static Feed feed;
  return feed;
}

}  // namespace

void Submit(bool enabled, State state) { CurrentFeed().Submit(enabled, state); }
void Stop() { CurrentFeed().Stop(); }

}  // namespace lightsync_rgb
