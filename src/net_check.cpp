#include "net_check.h"

#include <Arduino.h>
#include <errno.h>
#include <fcntl.h>
#include <lwip/netdb.h>
#include <lwip/sockets.h>
#include <string.h>

namespace probe {

namespace {

std::string errText(int err) {
  switch (err) {
    case ECONNREFUSED: return "connection refused";
    case ETIMEDOUT: return "connect timed out";
    case EHOSTUNREACH: return "host unreachable";
    case ENETUNREACH: return "no route (network unreachable)";
    default: return std::string("socket error ") + std::to_string(err);
  }
}

/** Addresses of one family. A literal IP of that family is returned as-is. */
std::vector<std::string> resolve(const char *host, int family, std::string &error, size_t maxAddrs) {
  std::vector<std::string> out;
  struct addrinfo hints;
  memset(&hints, 0, sizeof hints);
  hints.ai_family = family;
  hints.ai_socktype = SOCK_STREAM;
  struct addrinfo *res = nullptr;
  const int rc = getaddrinfo(host, nullptr, &hints, &res);
  if (rc != 0 || !res) {
    // No record of this family is normal (e.g. no AAAA); only note real failures.
    if (rc != EAI_NONAME && rc != EAI_FAIL) error = "DNS lookup failed (" + std::to_string(rc) + ")";
    return out;
  }
  for (struct addrinfo *p = res; p && out.size() < maxAddrs; p = p->ai_next) {
    char buf[INET6_ADDRSTRLEN] = {0};
    if (p->ai_family == AF_INET)
      inet_ntop(AF_INET, &reinterpret_cast<struct sockaddr_in *>(p->ai_addr)->sin_addr, buf, sizeof buf);
    else if (p->ai_family == AF_INET6)
      inet_ntop(AF_INET6, &reinterpret_cast<struct sockaddr_in6 *>(p->ai_addr)->sin6_addr, buf, sizeof buf);
    else
      continue;
    bool dup = false;
    for (const auto &a : out) dup = dup || a == buf;
    if (!dup) out.push_back(buf);
  }
  freeaddrinfo(res);
  return out;
}

/** Non-blocking connect with a timeout. Returns milliseconds, or -1 and sets error. */
int timedConnect(const std::string &addr, int family, uint16_t port, int timeoutMs, std::string &error) {
  struct sockaddr_storage ss;
  memset(&ss, 0, sizeof ss);
  socklen_t len;
  if (family == AF_INET) {
    auto *sa = reinterpret_cast<struct sockaddr_in *>(&ss);
    sa->sin_family = AF_INET;
    sa->sin_port = htons(port);
    inet_pton(AF_INET, addr.c_str(), &sa->sin_addr);
    len = sizeof(struct sockaddr_in);
  } else {
    auto *sa = reinterpret_cast<struct sockaddr_in6 *>(&ss);
    sa->sin6_family = AF_INET6;
    sa->sin6_port = htons(port);
    inet_pton(AF_INET6, addr.c_str(), &sa->sin6_addr);
    len = sizeof(struct sockaddr_in6);
  }

  const int fd = socket(family, SOCK_STREAM, IPPROTO_TCP);
  if (fd < 0) {
    error = "could not open a socket";
    return -1;
  }
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK);

  const uint32_t start = millis();
  int ms = -1;
  if (connect(fd, reinterpret_cast<struct sockaddr *>(&ss), len) == 0) {
    ms = millis() - start;
  } else if (errno != EINPROGRESS) {
    error = errText(errno);
  } else {
    fd_set wfds;
    FD_ZERO(&wfds);
    FD_SET(fd, &wfds);
    struct timeval tv = {timeoutMs / 1000, (timeoutMs % 1000) * 1000};
    const int sel = select(fd + 1, nullptr, &wfds, nullptr, &tv);
    if (sel == 0) {
      error = "connect timed out";
    } else if (sel < 0) {
      error = errText(errno);
    } else {
      int soErr = 0;
      socklen_t l = sizeof soErr;
      getsockopt(fd, SOL_SOCKET, SO_ERROR, &soErr, &l);
      if (soErr == 0) ms = millis() - start;
      else error = errText(soErr);
    }
  }
  close(fd);
  return ms;
}

}  // namespace

FamilyResult checkFamily(const char *host, uint16_t port, int family, int timeoutMs, size_t maxAddrs) {
  FamilyResult r;
  r.addresses = resolve(host, family, r.error, maxAddrs);
  for (const std::string &a : r.addresses) {
    std::string err;
    const int ms = timedConnect(a, family, port, timeoutMs, err);
    if (ms >= 0) {
      r.connected++;
      if (r.bestMs < 0 || ms < r.bestMs) r.bestMs = ms;
    } else {
      r.error = a + ": " + err;
    }
  }
  if (r.connected) r.error.clear();
  return r;
}

}  // namespace probe
