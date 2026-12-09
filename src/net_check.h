// DNS + TCP reachability checks over lwIP sockets (ESP-IDF / Arduino-ESP32).
#pragma once

#include <string>
#include <vector>

#include "probe_logic.h"

namespace probe {

/** Resolves host for one family (AF_INET or AF_INET6) and tries a TCP connect to up to maxAddrs addresses. */
FamilyResult checkFamily(const char *host, uint16_t port, int family, int timeoutMs, size_t maxAddrs = 4);

}  // namespace probe
