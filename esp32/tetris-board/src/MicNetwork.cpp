#include "MicNetwork.h"
#include <Preferences.h>
#include <WiFi.h>
#include <atomic>
#include <esp_http_server.h>
#include <lwip/sockets.h>
#include <unistd.h>

namespace MicNetwork {
namespace {
extern const char pageStart[] asm("_binary_web_mic_html_start");
extern const char pageEnd[] asm("_binary_web_mic_html_end");
httpd_handle_t server = nullptr;
char key[11] = {};
std::atomic<int> listener{-1};
std::atomic<bool> muted{true};
std::atomic<bool> pending{false};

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

void loadPassword() {
  // Generate once per board so the iPhone can remember this network.
  if (*key)
    return;
  Preferences prefs;
  const bool saved = prefs.begin("micstream");
  if (!saved || !prefs.getString("wifi", key, sizeof(key)) || strlen(key) != sizeof(key) - 1) {
    constexpr char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    for (unsigned i = 0; i < sizeof(key) - 1; ++i)
      key[i] = alphabet[esp_random() % (sizeof(alphabet) - 1)];
    if (saved)
      prefs.putString("wifi", key);
  }
  if (saved)
    prefs.end();
}
}

bool begin() {
  WiFi.persistent(false);
  if (!WiFi.mode(WIFI_AP))
    return false;
  loadPassword();
  if (!WiFi.softAP(Name, key, 6, false, 1))
    return false;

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

void stop() {
  muted = true;
  if (server) {
    httpd_stop(server);
    server = nullptr;
  }
  listener = -1;
  pending = false;
  outgoing = {};
  WiFi.mode(WIFI_OFF);
}

const char *password() { return key; }
bool listening() { return listener >= 0; }
void setMuted(bool value) { muted = value; }
void publish(const MicAudio::Frame &frame) { queueFrame(&frame); }
void notifyMuted() { queueFrame(nullptr); }
}
