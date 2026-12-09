// Copy this file to include/config.h and fill it in. config.h is ignored by git.
#pragma once
#include "targets.h"

#define PROBE_NAME "homelab-probe"

#define WIFI_SSID "your-wifi"
#define WIFI_PASSWORD "your-password"

// How often to check every target, and how long to wait for each TCP connection.
#define CHECK_INTERVAL_S 60
#define CONNECT_TIMEOUT_MS 3000

// What to watch: public sites and things on your own network.
static const ProbeTarget TARGETS[] = {
    {"dualstack.work.gd", 443},
    {"github.com", 443},
    {"one.one.one.one", 443},
    // {"192.168.1.1", 80},     // your router
    // {"nas.lan", 5000},       // a NAS on your LAN
};
