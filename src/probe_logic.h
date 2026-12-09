// Pure logic for dualstack-probe: verdicts, history and serialisation.
// No Arduino or ESP-IDF headers here, so it builds and is tested on a normal
// computer (see test/host).
#pragma once

#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace probe {

/** Result of trying one address family (IPv4 or IPv6) for one target. */
struct FamilyResult {
  std::vector<std::string> addresses;  // what DNS returned (or the literal IP)
  int connected = 0;                   // how many addresses accepted a TCP connection
  int bestMs = -1;                     // fastest successful connect, -1 if none
  std::string error;                   // last error, empty if none
  bool ok() const { return connected > 0; }
};

/** Same verdict names as dualstack-mcp's dualstack_check. */
enum class Verdict { DualStack, Ipv4Only, Ipv6Only, Ipv6Broken, Ipv4Broken, Unreachable };

inline const char *verdictName(Verdict v) {
  switch (v) {
    case Verdict::DualStack: return "dual-stack";
    case Verdict::Ipv4Only: return "ipv4-only";
    case Verdict::Ipv6Only: return "ipv6-only";
    case Verdict::Ipv6Broken: return "ipv6-broken";
    case Verdict::Ipv4Broken: return "ipv4-broken";
    case Verdict::Unreachable: return "unreachable";
  }
  return "unreachable";
}

inline Verdict verdictFor(const FamilyResult &v4, const FamilyResult &v6) {
  const bool has4 = !v4.addresses.empty(), has6 = !v6.addresses.empty();
  if (v4.ok() && v6.ok()) return Verdict::DualStack;
  if (v4.ok() && !has6) return Verdict::Ipv4Only;
  if (v6.ok() && !has4) return Verdict::Ipv6Only;
  if (v4.ok() && has6) return Verdict::Ipv6Broken;
  if (v6.ok() && has4) return Verdict::Ipv4Broken;
  return Verdict::Unreachable;
}

/** Success counters since boot, per target. */
struct History {
  uint32_t runs = 0, ok4 = 0, ok6 = 0, tried4 = 0, tried6 = 0;
  void add(const FamilyResult &v4, const FamilyResult &v6) {
    runs++;
    if (!v4.addresses.empty()) { tried4++; if (v4.ok()) ok4++; }
    if (!v6.addresses.empty()) { tried6++; if (v6.ok()) ok6++; }
  }
};

struct TargetStatus {
  std::string host;
  uint16_t port = 443;
  FamilyResult v4, v6;
  History history;
  bool checked = false;
};

struct NetworkInfo {
  std::string ssid;
  int rssi = 0;
  std::string ipv4;
  std::string ipv6LinkLocal;
  std::vector<std::string> ipv6Global;
  bool hasIpv6Route() const { return !ipv6Global.empty(); }
};

struct Status {
  std::string probe;
  std::string firmware;
  uint32_t uptimeS = 0;
  uint32_t intervalS = 60;
  uint32_t lastCheckS = 0;  // uptime when the last round finished, 0 if none yet
  NetworkInfo network;
  std::vector<TargetStatus> targets;
};

inline std::string jsonEscape(const std::string &s) {
  std::string out;
  out.reserve(s.size() + 2);
  for (unsigned char c : s) {
    switch (c) {
      case '"': out += "\\\""; break;
      case '\\': out += "\\\\"; break;
      case '\n': out += "\\n"; break;
      case '\r': out += "\\r"; break;
      case '\t': out += "\\t"; break;
      default:
        if (c < 0x20) {
          char buf[8];
          snprintf(buf, sizeof buf, "\\u%04x", c);
          out += buf;
        } else out += static_cast<char>(c);
    }
  }
  return out;
}

inline std::string q(const std::string &s) { return "\"" + jsonEscape(s) + "\""; }

inline std::string strList(const std::vector<std::string> &v) {
  std::string out = "[";
  for (size_t i = 0; i < v.size(); i++) out += (i ? "," : "") + q(v[i]);
  return out + "]";
}

inline std::string familyJson(const FamilyResult &f, uint32_t ok, uint32_t tried) {
  std::string out = "{\"addresses\":" + strList(f.addresses);
  out += ",\"ok\":" + std::string(f.ok() ? "true" : "false");
  out += ",\"connected\":" + std::to_string(f.connected);
  out += ",\"ms\":" + (f.bestMs >= 0 ? std::to_string(f.bestMs) : std::string("null"));
  out += ",\"error\":" + (f.error.empty() ? std::string("null") : q(f.error));
  out += ",\"successRate\":" + (tried ? std::to_string(ok * 100 / tried) : std::string("null"));
  return out + "}";
}

/** The /status.json document. dualstack-mcp's probe_status tool reads this. */
inline std::string toJson(const Status &s) {
  std::string out = "{\"schema\":1";
  out += ",\"probe\":" + q(s.probe);
  out += ",\"firmware\":" + q(s.firmware);
  out += ",\"uptimeS\":" + std::to_string(s.uptimeS);
  out += ",\"intervalS\":" + std::to_string(s.intervalS);
  out += ",\"lastCheckS\":" + (s.lastCheckS ? std::to_string(s.lastCheckS) : std::string("null"));
  out += ",\"network\":{\"ssid\":" + q(s.network.ssid) + ",\"rssi\":" + std::to_string(s.network.rssi) +
         ",\"ipv4\":" + q(s.network.ipv4) + ",\"ipv6LinkLocal\":" + q(s.network.ipv6LinkLocal) +
         ",\"ipv6Global\":" + strList(s.network.ipv6Global) +
         ",\"ipv6Route\":" + (s.network.hasIpv6Route() ? "true" : "false") + "}";
  out += ",\"targets\":[";
  for (size_t i = 0; i < s.targets.size(); i++) {
    const TargetStatus &t = s.targets[i];
    out += i ? "," : "";
    out += "{\"host\":" + q(t.host) + ",\"port\":" + std::to_string(t.port);
    out += ",\"checked\":" + std::string(t.checked ? "true" : "false");
    out += ",\"verdict\":" + (t.checked ? q(verdictName(verdictFor(t.v4, t.v6))) : std::string("null"));
    out += ",\"ipv4\":" + familyJson(t.v4, t.history.ok4, t.history.tried4);
    out += ",\"ipv6\":" + familyJson(t.v6, t.history.ok6, t.history.tried6);
    out += ",\"runs\":" + std::to_string(t.history.runs) + "}";
  }
  return out + "]}";
}

/** Escapes a Prometheus label value. */
inline std::string promLabel(const std::string &s) {
  std::string out;
  for (char c : s) {
    if (c == '\\' || c == '"') out += '\\';
    if (c == '\n') { out += "\\n"; continue; }
    out += c;
  }
  return out;
}

/** The /metrics document, for Prometheus and Grafana. */
inline std::string toPrometheus(const Status &s) {
  std::string out;
  out += "# HELP dualstack_probe_up 1 if the target accepted a TCP connection over this address family.\n";
  out += "# TYPE dualstack_probe_up gauge\n";
  out += "# HELP dualstack_probe_connect_ms Fastest TCP connect time in milliseconds.\n";
  out += "# TYPE dualstack_probe_connect_ms gauge\n";
  for (const TargetStatus &t : s.targets) {
    if (!t.checked) continue;
    const std::string base = "target=\"" + promLabel(t.host) + "\",port=\"" + std::to_string(t.port) + "\"";
    const FamilyResult *fams[2] = {&t.v4, &t.v6};
    const char *names[2] = {"ipv4", "ipv6"};
    for (int i = 0; i < 2; i++) {
      if (fams[i]->addresses.empty()) continue;
      const std::string l = "{" + base + ",family=\"" + names[i] + "\"}";
      out += "dualstack_probe_up" + l + " " + (fams[i]->ok() ? "1" : "0") + "\n";
      if (fams[i]->bestMs >= 0) out += "dualstack_probe_connect_ms" + l + " " + std::to_string(fams[i]->bestMs) + "\n";
    }
  }
  out += "# HELP dualstack_probe_wifi_rssi_dbm Wi-Fi signal strength.\n# TYPE dualstack_probe_wifi_rssi_dbm gauge\n";
  out += "dualstack_probe_wifi_rssi_dbm " + std::to_string(s.network.rssi) + "\n";
  out += "# HELP dualstack_probe_ipv6_route 1 if the probe has a global IPv6 address.\n# TYPE dualstack_probe_ipv6_route gauge\n";
  out += "dualstack_probe_ipv6_route " + std::string(s.network.hasIpv6Route() ? "1" : "0") + "\n";
  out += "# HELP dualstack_probe_uptime_seconds Seconds since boot.\n# TYPE dualstack_probe_uptime_seconds counter\n";
  out += "dualstack_probe_uptime_seconds " + std::to_string(s.uptimeS) + "\n";
  return out;
}

}  // namespace probe
