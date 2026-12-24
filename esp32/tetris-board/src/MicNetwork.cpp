#include "MicNetwork.h"
#include <WiFi.h>
#include <atomic>
#include <esp_http_server.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <lwip/sockets.h>
#include <unistd.h>

namespace MicNetwork {
namespace {
extern const char pageStart[] asm("_binary_web_mic_html_start");
extern const char pageEnd[] asm("_binary_web_mic_html_end");
httpd_handle_t server = nullptr;
constexpr char key[] = "mic12345";
std::atomic<int> listener{-1};
std::atomic<bool> muted{true};
std::atomic<bool> pending{false};

// One retained word, no flash writes. Only the launcher task writes it.
enum Stage : uint32_t { Starting = 0x4d494300, Waiting, Joined, Serving, Streaming, Closing };
RTC_NOINIT_ATTR volatile uint32_t lastStage;
enum class Link { Offline, Associated, Addressed };
std::atomic<Link> link{Link::Offline};
uint32_t joinedAt;

// Runs on the Arduino event task. Do all server and display work in loop().
void wifiEvent(arduino_event_id_t event) {
  if (event == ARDUINO_EVENT_WIFI_AP_STACONNECTED)
    link = Link::Associated;
  else if (event == ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED)
    link = Link::Addressed;
  else if (event == ARDUINO_EVENT_WIFI_AP_STADISCONNECTED || event == ARDUINO_EVENT_WIFI_AP_STOP)
    link = Link::Offline;
}

// One bounded handoff to the HTTP task. A slow phone never stalls the
// launcher, and a backlog cannot build up in the application.
MicAudio::Frame outgoing;
bool muteMessage;
int recipient;

esp_err_t page(httpd_req_t *req) {
  httpd_resp_set_type(req, "text/html; charset=utf-8");
  httpd_resp_set_hdr(req, "Cache-Control", "no-store");
  httpd_resp_set_hdr(req, "X-Frame-Options", "DENY");
  return httpd_resp_send(req, pageStart, pageEnd - pageStart);
}

esp_err_t connectListener(httpd_req_t *req) {
  const int fd = httpd_req_to_sockfd(req);
  char origin[40];
  // Only the local player may initiate a stream. No commands from the phone.
  if (req->method != HTTP_GET || listener >= 0 ||
      httpd_ws_get_fd_info(req->handle, fd) != HTTPD_WS_CLIENT_WEBSOCKET ||
      httpd_req_get_hdr_value_str(req, "Origin", origin, sizeof(origin)) != ESP_OK ||
      strcmp(origin, "http://192.168.4.1") != 0)
    return ESP_FAIL;
  int on = 1;
  setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &on, sizeof(on));
  listener = fd;
  return ESP_OK;
}

void disconnect(httpd_handle_t, int fd) {
  if (listener == fd)
    listener = -1;
  ::close(fd); // httpd delegates socket cleanup to its close callback
}

void sendFrame(void *) {
  if (listener == recipient && muted == muteMessage) {
    static uint8_t notice[] = "muted";
    httpd_ws_frame_t packet = {};
    packet.final = true;
    packet.type = muteMessage ? HTTPD_WS_TYPE_TEXT : HTTPD_WS_TYPE_BINARY;
    packet.payload = muteMessage ? notice : reinterpret_cast<uint8_t *>(outgoing.samples);
    packet.len = muteMessage ? sizeof(notice) - 1 : sizeof(outgoing.samples);
    if (httpd_ws_send_frame_async(server, recipient, &packet) != ESP_OK) {
      listener = -1;
      shutdown(recipient, SHUT_RDWR);
    }
  }
  pending = false;
}

void queueFrame(const MicAudio::Frame *frame) {
  const int fd = listener;
  if (fd < 0 || pending)
    return;
  recipient = fd;
  muteMessage = !frame;
  if (frame)
    outgoing = *frame;
  pending = true;
  if (httpd_queue_work(server, sendFrame, nullptr) != ESP_OK)
    pending = false;
}

bool startServer() {
  httpd_config_t config = HTTPD_DEFAULT_CONFIG();
  config.max_open_sockets = 4;
  config.max_uri_handlers = 2;
  config.lru_purge_enable = true;
  config.send_wait_timeout = 1;
  config.recv_wait_timeout = 1;
  config.close_fn = disconnect;
  if (httpd_start(&server, &config) != ESP_OK)
    return false;
  httpd_uri_t root = {}, stream = {};
  root.uri = "/";
  root.method = HTTP_GET;
  root.handler = page;
  stream.uri = "/audio";
  stream.method = HTTP_GET;
  stream.is_websocket = true;
  stream.handler = connectListener;
  return httpd_register_uri_handler(server, &root) == ESP_OK &&
         httpd_register_uri_handler(server, &stream) == ESP_OK;
}

void stopServer() {
  if (server) {
    httpd_stop(server);
    server = nullptr;
  }
  listener = -1;
  pending = false;
  outgoing = {};
}
}

const char *takeReset(const char *&stage) {
  const uint32_t saved = lastStage;
  lastStage = 0;
  if (saved < Starting || saved > Closing)
    return nullptr;
  const char *const names[] = {"Startup", "Wi-Fi join", "DHCP", "Web server", "Audio", "Shutdown"};
  stage = names[saved - Starting];
  switch (esp_reset_reason()) {
    case ESP_RST_BROWNOUT: return "Brownout";
    case ESP_RST_PANIC: return "Panic";
    case ESP_RST_INT_WDT: return "IRQ WDT";
    case ESP_RST_TASK_WDT: return "Task WDT";
    case ESP_RST_WDT: return "Watchdog";
    default: return nullptr;
  }
}

bool begin() {
  lastStage = Starting;
  link = Link::Offline;
  static const auto handler = WiFi.onEvent(wifiEvent);
  (void)handler;
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_AP))
    return false;
  // Limit current spikes during association. Keep brownout detection enabled.
  if (esp_wifi_set_max_tx_power(WIFI_POWER_5dBm) != ESP_OK ||
      !WiFi.softAP(Name, key, 6, false, 1))
    return false;
  lastStage = Waiting;
  Serial.printf("MicStream: waiting for Wi-Fi, CPU %u MHz, TX limit 5 dBm\n", getCpuFrequencyMhz());
  return true;
}

bool service() {
  const Link current = link.load();
  if (current == Link::Offline) {
    if (server)
      stopServer();
    if (lastStage != Waiting)
      lastStage = Waiting;
    return true;
  }
  if (current == Link::Associated && !server) {
    if (lastStage != Joined) {
      lastStage = Joined;
      joinedAt = millis();
      Serial.println(F("MicStream: phone joined, waiting for DHCP"));
    }
    // A phone reusing an address may skip the DHCP event.
    if (millis() - joinedAt < 2000)
      return true;
  }
  if (!server) {
    lastStage = Serving;
    Serial.println(F("MicStream: starting web server"));
    if (!startServer())
      return false;
  }
  const Stage stage = listening() ? Streaming : Serving;
  if (lastStage != stage) {
    lastStage = stage;
    Serial.println(stage == Streaming ? F("MicStream: player connected") : F("MicStream: player stopped"));
  }
  return true;
}

void stop() {
  lastStage = Closing;
  muted = true;
  stopServer();
  WiFi.mode(WIFI_OFF);
  lastStage = 0;
}

const char *password() { return key; }
bool listening() { return listener >= 0; }
void setMuted(bool value) { muted = value; }
void publish(const MicAudio::Frame &frame) { queueFrame(&frame); }
void notifyMuted() { queueFrame(nullptr); }
}
