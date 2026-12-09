// Host tests for probe_logic.h. Run: make -C test/host
#include "../../src/probe_logic.h"

#include <cstdio>
#include <cstdlib>
#include <string>

using namespace probe;

static int failures = 0;
#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); \
      failures++;                                                      \
    }                                                                  \
  } while (0)

static bool contains(const std::string &s, const std::string &part) { return s.find(part) != std::string::npos; }

static FamilyResult fam(std::initializer_list<const char *> addrs, int connected, int ms = -1, const char *err = "") {
  FamilyResult f;
  for (const char *a : addrs) f.addresses.push_back(a);
  f.connected = connected;
  f.bestMs = ms;
  f.error = err;
  return f;
}

static void test_verdicts() {
  CHECK(verdictFor(fam({"192.0.2.1"}, 1, 10), fam({"2001:db8::1"}, 1, 12)) == Verdict::DualStack);
  CHECK(verdictFor(fam({"192.0.2.1"}, 1, 10), fam({}, 0)) == Verdict::Ipv4Only);
  CHECK(verdictFor(fam({}, 0), fam({"2001:db8::1"}, 1, 12)) == Verdict::Ipv6Only);
  CHECK(verdictFor(fam({"192.0.2.1"}, 1, 10), fam({"2001:db8::1"}, 0, -1, "EHOSTUNREACH")) == Verdict::Ipv6Broken);
  CHECK(verdictFor(fam({"192.0.2.1"}, 0, -1, "timeout"), fam({"2001:db8::1"}, 1, 9)) == Verdict::Ipv4Broken);
  CHECK(verdictFor(fam({"192.0.2.1"}, 0), fam({}, 0)) == Verdict::Unreachable);
  CHECK(std::string(verdictName(Verdict::Ipv6Broken)) == "ipv6-broken");
}

static void test_history() {
  History h;
  h.add(fam({"192.0.2.1"}, 1, 5), fam({"2001:db8::1"}, 0));
  h.add(fam({"192.0.2.1"}, 1, 5), fam({"2001:db8::1"}, 1, 7));
  h.add(fam({"192.0.2.1"}, 0), fam({}, 0));  // no AAAA this time: not counted as an IPv6 attempt
  CHECK(h.runs == 3);
  CHECK(h.tried4 == 3 && h.ok4 == 2);
  CHECK(h.tried6 == 2 && h.ok6 == 1);
}

static void test_json_escaping() {
  CHECK(jsonEscape("a\"b\\c\nd") == "a\\\"b\\\\c\\nd");
  CHECK(jsonEscape(std::string("x\x01y")) == "x\\u0001y");
}

static Status sample() {
  Status s;
  s.probe = "lab \"probe\"";
  s.firmware = "0.1.0";
  s.uptimeS = 120;
  s.intervalS = 60;
  s.lastCheckS = 118;
  s.network.ssid = "home";
  s.network.rssi = -58;
  s.network.ipv4 = "192.168.1.50";
  s.network.ipv6LinkLocal = "fe80::1";
  s.network.ipv6Global = {"2001:db8:1::50"};
  TargetStatus t;
  t.host = "example.com";
  t.port = 443;
  t.v4 = fam({"192.0.2.10"}, 1, 21);
  t.v6 = fam({"2001:db8::10"}, 0, -1, "connect timed out");
  t.history.add(t.v4, t.v6);
  t.checked = true;
  s.targets.push_back(t);
  TargetStatus pending;
  pending.host = "nas.lan";
  pending.port = 5000;
  s.targets.push_back(pending);
  return s;
}

static void test_json_document() {
  const std::string j = toJson(sample());
  CHECK(contains(j, "\"schema\":1"));
  CHECK(contains(j, "\"probe\":\"lab \\\"probe\\\"\""));
  CHECK(contains(j, "\"ipv6Route\":true"));
  CHECK(contains(j, "\"verdict\":\"ipv6-broken\""));
  CHECK(contains(j, "\"ms\":21"));
  CHECK(contains(j, "\"error\":\"connect timed out\""));
  CHECK(contains(j, "\"successRate\":100"));
  CHECK(contains(j, "\"successRate\":0"));
  CHECK(contains(j, "{\"host\":\"nas.lan\",\"port\":5000,\"checked\":false,\"verdict\":null"));
  // Balanced braces and brackets: a cheap structural check.
  int depth = 0;
  bool inStr = false;
  for (size_t i = 0; i < j.size(); i++) {
    if (j[i] == '\\' && inStr) { i++; continue; }
    if (j[i] == '"') inStr = !inStr;
    if (inStr) continue;
    if (j[i] == '{' || j[i] == '[') depth++;
    if (j[i] == '}' || j[i] == ']') depth--;
    CHECK(depth >= 0);
  }
  CHECK(depth == 0 && !inStr);
}

static void test_prometheus() {
  const std::string m = toPrometheus(sample());
  CHECK(contains(m, "dualstack_probe_up{target=\"example.com\",port=\"443\",family=\"ipv4\"} 1\n"));
  CHECK(contains(m, "dualstack_probe_up{target=\"example.com\",port=\"443\",family=\"ipv6\"} 0\n"));
  CHECK(contains(m, "dualstack_probe_connect_ms{target=\"example.com\",port=\"443\",family=\"ipv4\"} 21\n"));
  CHECK(!contains(m, "nas.lan"));  // not checked yet: no samples
  CHECK(contains(m, "dualstack_probe_wifi_rssi_dbm -58\n"));
  CHECK(contains(m, "dualstack_probe_ipv6_route 1\n"));
  CHECK(promLabel("a\"b\\c") == "a\\\"b\\\\c");
}

int main(int argc, char **argv) {
  // --sample prints a status document; dualstack-mcp's tests use it as a contract fixture.
  if (argc > 1 && std::string(argv[1]) == "--sample") {
    std::puts(toJson(sample()).c_str());
    return 0;
  }
  test_verdicts();
  test_history();
  test_json_escaping();
  test_json_document();
  test_prometheus();
  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("all host tests passed");
  return 0;
}
