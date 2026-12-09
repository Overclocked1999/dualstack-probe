// dualstack-probe: watches IPv4/IPv6 reachability from inside your own network.
//
// Every CHECK_INTERVAL_S seconds it resolves each target's A and AAAA records
// and tries a TCP connection over both families. Results are served on the LAN:
//   /             live dashboard
//   /status.json  JSON for scripts and dualstack-mcp's probe_status tool
//   /metrics      Prometheus metrics

#include <Arduino.h>
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <lwip/sockets.h>

#if __has_include("config.h")
#include "config.h"
#else
#error "Copy include/config.example.h to include/config.h and fill in your Wi-Fi and targets."
#endif

#include "dashboard.h"
#include "net_check.h"
#include "probe_logic.h"

#define FIRMWARE_VERSION "0.1.0"

static WebServer server(80);
static SemaphoreHandle_t lock;
static probe::Status status;  // guarded by lock

static constexpr size_t TARGET_COUNT = sizeof(TARGETS) / sizeof(TARGETS[0]);

static void refreshNetworkInfo(probe::NetworkInfo &n) {
  n.ssid = WiFi.SSID().c_str();
  n.rssi = WiFi.RSSI();
  n.ipv4 = WiFi.localIP().toString().c_str();
  n.ipv6LinkLocal = WiFi.linkLocalIPv6().toString().c_str();
  n.ipv6Global.clear();
  const IPAddress g = WiFi.globalIPv6();
  if (g != IPAddress(IPv6)) n.ipv6Global.push_back(g.toString().c_str());
}

/** Runs on its own task so slow connects never block the web server. */
static void checkTask(void *) {
  for (;;) {
    if (WiFi.status() == WL_CONNECTED) {
      for (size_t i = 0; i < TARGET_COUNT; i++) {
        const probe::FamilyResult v4 = probe::checkFamily(TARGETS[i].host, TARGETS[i].port, AF_INET, CONNECT_TIMEOUT_MS);
        const probe::FamilyResult v6 = probe::checkFamily(TARGETS[i].host, TARGETS[i].port, AF_INET6, CONNECT_TIMEOUT_MS);
        xSemaphoreTake(lock, portMAX_DELAY);
        probe::TargetStatus &t = status.targets[i];
        t.v4 = v4;
        t.v6 = v6;
        t.history.add(v4, v6);
        t.checked = true;
        xSemaphoreGive(lock);
        Serial.printf("[check] %s:%u  %s\n", TARGETS[i].host, TARGETS[i].port, probe::verdictName(probe::verdictFor(v4, v6)));
      }
      xSemaphoreTake(lock, portMAX_DELAY);
      status.lastCheckS = millis() / 1000;
      xSemaphoreGive(lock);
    }
    vTaskDelay(pdMS_TO_TICKS(CHECK_INTERVAL_S * 1000UL));
  }
}

static probe::Status snapshot() {
  xSemaphoreTake(lock, portMAX_DELAY);
  probe::Status copy = status;
  xSemaphoreGive(lock);
  copy.uptimeS = millis() / 1000;
  refreshNetworkInfo(copy.network);
  return copy;
}

static void sendJson() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("Access-Control-Allow-Origin", "*");
  server.send(200, "application/json", probe::toJson(snapshot()).c_str());
}

void setup() {
  Serial.begin(115200);
  delay(200);
  Serial.printf("\ndualstack-probe %s (%s)\n", FIRMWARE_VERSION, PROBE_NAME);

  lock = xSemaphoreCreateMutex();
  status.probe = PROBE_NAME;
  status.firmware = FIRMWARE_VERSION;
  status.intervalS = CHECK_INTERVAL_S;
  for (size_t i = 0; i < TARGET_COUNT; i++) {
    probe::TargetStatus t;
    t.host = TARGETS[i].host;
    t.port = TARGETS[i].port;
    status.targets.push_back(t);
  }

  WiFi.mode(WIFI_STA);
  WiFi.enableIPv6(true);  // must be called before begin()
  WiFi.setHostname(PROBE_NAME);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Connecting to Wi-Fi");
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print('.');
  }
  Serial.printf("\nIPv4 %s\n", WiFi.localIP().toString().c_str());
  delay(3000);  // give SLAAC a moment to hand out a global IPv6 address
  Serial.printf("IPv6 %s / %s\n", WiFi.linkLocalIPv6().toString().c_str(), WiFi.globalIPv6().toString().c_str());

  if (MDNS.begin(PROBE_NAME)) MDNS.addService("http", "tcp", 80);

  server.on("/", HTTP_GET, [] { server.send_P(200, "text/html; charset=utf-8", DASHBOARD_HTML); });
  server.on("/status.json", HTTP_GET, sendJson);
  server.on("/metrics", HTTP_GET, [] { server.send(200, "text/plain; version=0.0.4", probe::toPrometheus(snapshot()).c_str()); });
  server.onNotFound([] { server.send(404, "text/plain", "not found"); });
  server.begin();
  Serial.printf("Dashboard: http://%s/  or  http://%s.local/\n", WiFi.localIP().toString().c_str(), PROBE_NAME);

  xTaskCreatePinnedToCore(checkTask, "checks", 8192, nullptr, 1, nullptr, 0);
}

void loop() {
  server.handleClient();
  static uint32_t lastReconnect = 0;
  if (WiFi.status() != WL_CONNECTED && millis() - lastReconnect > 10000) {
    lastReconnect = millis();
    Serial.println("Wi-Fi lost, reconnecting");
    WiFi.reconnect();
  }
  delay(2);
}
