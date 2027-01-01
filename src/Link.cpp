#ifndef DEMO
#include "Link.h"

#include <ESPmDNS.h>
#include <HTTPClient.h>
#include <WiFi.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#include "secrets.example.h"
#endif

namespace link_ {
namespace {

constexpr uint32_t kWifiMs = 15000;
constexpr int kConnectMs = 4000;
constexpr uint16_t kReplyMs = 40000;  // 中継があきらめる時間(25秒)より長くする
constexpr int kHelloId = 0;

struct Result {
  int id;
  Fault fault;
  Page page;
};
QueueHandle_t orders, results;
volatile const char* doing = "";
IPAddress relay;

bool configured() { return strlen(WIFI_SSID) && !strstr(WIFI_SSID, "ここに") && !strstr(RELAY_KEY, "ここに") && strlen(RELAY_KEY) >= 16; }

bool connectWifi() {
  if (WiFi.status() == WL_CONNECTED) return true;
  doing = "Wi-Fiにつないでいます";
  relay = IPAddress();
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASS);
  for (const uint32_t t = millis(); millis() - t < kWifiMs; delay(100))
    if (WiFi.status() == WL_CONNECTED) {
      static bool mdns = MDNS.begin("core2-adventure");
      (void)mdns;
      return true;
    }
  return false;
}

bool findRelay() {
  if ((uint32_t)relay) return true;
  doing = "中継を探しています";
  if (relay.fromString(RELAY_HOST)) return true;
  String name = RELAY_HOST;
  if (name.endsWith(".local")) {
    name.remove(name.length() - 6);
    for (int i = 0; i < 3 && !(uint32_t)relay; ++i) relay = MDNS.queryHost(name, 2000);
  } else {
    WiFi.hostByName(RELAY_HOST, relay);
  }
  return (uint32_t)relay != 0;
}

Fault post(const char* path, const std::string& body, std::string& reply) {
  if (!configured()) return Fault::NoSettings;
  if (!connectWifi()) return Fault::Wifi;
  if (!findRelay()) return Fault::NoRelay;
  doing = "";
  WiFiClient client;
  HTTPClient http;
  http.useHTTP10(true);
  http.setConnectTimeout(kConnectMs);
  http.setTimeout(kReplyMs);
  if (!http.begin(client, relay.toString(), RELAY_PORT, path)) return Fault::NoRelay;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("X-Adventure-Key", RELAY_KEY);
  const int code = http.POST((uint8_t*)body.data(), body.size());
  if (code <= 0) {
    http.end();
    if (code == HTTPC_ERROR_READ_TIMEOUT) return Fault::Timeout;
    relay = IPAddress();  // 中継のアドレスが変わったのかもしれないので、次は探し直す
    return Fault::NoRelay;
  }
  reply = http.getString().c_str();
  http.end();
  return Fault::None;
}

void run(void*) {
  for (;;) {
    Order* order = nullptr;
    xQueueReceive(orders, &order, portMAX_DELAY);
    std::string reply;
    if (order->id == kHelloId) {
      post("/hello", "{}", reply);
    } else {
      auto* r = new Result();
      r->id = order->id;
      r->fault = post(order->path().c_str(), order->body(), reply);
      if (r->fault == Fault::None) r->fault = parseReply(reply, r->page);
      xQueueSend(results, &r, portMAX_DELAY);
    }
    doing = "";
    delete order;
  }
}

}  // namespace

void begin() {
  WiFi.persistent(false);  // Wi-Fiの情報を保存領域に残さない
  WiFi.mode(WIFI_STA);
  orders = xQueueCreate(4, sizeof(Order*));
  results = xQueueCreate(4, sizeof(Result*));
  xTaskCreatePinnedToCore(run, "link", 8192, nullptr, 1, nullptr, 0);
}

void send(const Order& order) {
  auto* o = new Order(order);
  if (xQueueSend(orders, &o, 0) != pdTRUE) {
    delete o;
    auto* r = new Result();
    r->id = order.id;
    r->fault = Fault::Busy;
    if (xQueueSend(results, &r, 0) != pdTRUE) delete r;
  }
}

void hello() {
  Order o;
  o.id = kHelloId;
  send(o);
}

bool receive(int& orderId, Fault& fault, Page& page) {
  Result* r = nullptr;
  if (xQueueReceive(results, &r, 0) != pdTRUE) return false;
  orderId = r->id;
  fault = r->fault;
  page = r->page;
  delete r;
  return true;
}

const char* status() { return (const char*)doing; }

}  // namespace link_
#endif
