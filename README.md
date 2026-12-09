# dualstack-probe

**An ESP32 that watches IPv4 and IPv6 reachability from inside your own network.**

Checking a site from a server tells you whether *the site* works. It doesn't tell you whether *your* network can reach it over IPv6, whether your router's IPv6 broke after a firmware update, or whether the NAS answers on its IPv6 address. An ESP32 board that costs a few euros can tell you, around the clock, from your own Wi-Fi.

Every minute the probe resolves each target's A and AAAA records, tries a TCP connection over both, and serves the results on your LAN:

| URL | What |
|---|---|
| `http://homelab-probe.local/` | live dashboard |
| `/status.json` | JSON for scripts, and for [dualstack-mcp](https://github.com/Overclocked1999/dualstack-mcp)'s `probe_status` tool |
| `/metrics` | Prometheus metrics, ready for Grafana |

![The dashboard](docs/dashboard.png)
*Dashboard with example data: a dual-stack site, two IPv4-only targets, and a NAS whose IPv6 address refuses connections.*

## What it reports

For each target, the same verdicts as dualstack-mcp's `dualstack_check`:

| Verdict | Meaning |
|---|---|
| `dual-stack` | reachable over IPv4 and IPv6 |
| `ipv4-only` / `ipv6-only` | only one family has DNS records |
| `ipv6-broken` / `ipv4-broken` | records exist but connections fail on that family |
| `unreachable` | nothing connected |

Plus the fastest connect time, every address DNS returned, the last error, and the success rate since boot. The probe also shows its own addressing (IPv4, IPv6 link-local and global, Wi-Fi signal). No global IPv6 address on the probe usually means your router isn't handing out IPv6 at all.

## Hardware

Any ESP32 with Wi-Fi: a classic ESP32 DevKit, ESP32-S3 or ESP32-C3. USB power, nothing else.

## Setup

1. Install [PlatformIO](https://platformio.org/install) (VS Code extension or `pip install platformio`).
2. Copy the config and fill it in:
   ```bash
   cp include/config.example.h include/config.h
   ```
   ```cpp
   #define PROBE_NAME "homelab-probe"
   #define WIFI_SSID "your-wifi"
   #define WIFI_PASSWORD "your-password"
   #define CHECK_INTERVAL_S 60

   static const ProbeTarget TARGETS[] = {
       {"dualstack.work.gd", 443},
       {"github.com", 443},
       {"192.168.1.1", 80},   // your router
       {"nas.lan", 5000},     // something on your LAN
   };
   ```
   `config.h` is in `.gitignore`, so your Wi-Fi password never ends up in git.
3. Plug in the board, then build and flash:
   ```bash
   pio run -t upload
   pio device monitor
   ```
   The serial monitor prints the probe's addresses and the dashboard URL.

## Prometheus and Grafana

```yaml
# prometheus.yml
scrape_configs:
  - job_name: dualstack-probe
    scrape_interval: 60s
    static_configs:
      - targets: ["homelab-probe.local:80"]
```

Metrics: `dualstack_probe_up{target,port,family}` (1/0), `dualstack_probe_connect_ms{target,port,family}`, `dualstack_probe_wifi_rssi_dbm`, `dualstack_probe_ipv6_route`, `dualstack_probe_uptime_seconds`.

An alert for "IPv6 went down while IPv4 still works":

```promql
dualstack_probe_up{family="ipv6"} == 0 and on(target) dualstack_probe_up{family="ipv4"} == 1
```

## Ask your AI assistant

With dualstack-mcp configured to know your probe, an assistant can answer *"is IPv6 working at home right now?"* from the probe's live data:

```json
{
  "mcpServers": {
    "dualstack": {
      "command": "npx",
      "args": ["-y", "dualstack-mcp"],
      "env": { "DUALSTACK_PROBES": "home=http://homelab-probe.local" }
    }
  }
}
```

dualstack-mcp only ever contacts the probe URLs you list there; the assistant picks a probe by name and can't point the tool anywhere else.

## How it works

- `src/net_check.cpp` resolves with `getaddrinfo` per address family and connects with non-blocking lwIP sockets and a timeout, up to four addresses per family.
- Checks run on their own FreeRTOS task, so a slow target never blocks the web server.
- `src/probe_logic.h` holds the verdicts, history and JSON/Prometheus output. It has no Arduino dependencies and is unit-tested on a normal computer: `make -C test/host` (runs under AddressSanitizer and UBSan).
- Arduino-ESP32 3.x or newer is required for `WiFi.enableIPv6()`; `platformio.ini` uses the pioarduino platform, which ships it.

## Security notes

- The probe serves read-only status on your LAN with no authentication. Don't port-forward it to the internet.
- It only makes outbound TCP connections to the targets you configure; it never sends data to them.

## License

MIT
