#include "net.hpp"

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

namespace net {

namespace {
double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
void setNonBlocking(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
void setNoDelay(int fd) {
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
}
std::string addrToString(const sockaddr* sa) {
    char buf[INET6_ADDRSTRLEN] = "?";
    if (sa->sa_family == AF_INET)
        inet_ntop(AF_INET, &((const sockaddr_in*)sa)->sin_addr, buf, sizeof buf);
    else if (sa->sa_family == AF_INET6) {
        auto* a6 = (const sockaddr_in6*)sa;
        if (IN6_IS_ADDR_V4MAPPED(&a6->sin6_addr))
            inet_ntop(AF_INET, &a6->sin6_addr.s6_addr[12], buf, sizeof buf);
        else
            inet_ntop(AF_INET6, &a6->sin6_addr, buf, sizeof buf);
    }
    return buf;
}
}  // namespace

void Connection::fail(const std::string& msg) {
    error_ = msg;
    if (fd_ >= 0) ::close(fd_);
    if (listenFd_ >= 0) ::close(listenFd_);
    fd_ = listenFd_ = -1;
    state_ = State::Failed;
}

bool Connection::host(int port) {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    close();
    error_.clear();
    // Dual-Stack-Socket: nimmt IPv6 und IPv4 an
    int fd = socket(AF_INET6, SOCK_STREAM, 0);
    bool v6 = fd >= 0;
    if (!v6) fd = socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0) { fail(std::string("socket: ") + std::strerror(errno)); return false; }
    int one = 1, zero = 0;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    int rc;
    if (v6) {
        setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, &zero, sizeof zero);
        sockaddr_in6 a{};
        a.sin6_family = AF_INET6;
        a.sin6_addr = in6addr_any;
        a.sin6_port = htons(uint16_t(port));
        rc = bind(fd, (sockaddr*)&a, sizeof a);
    } else {
        sockaddr_in a{};
        a.sin_family = AF_INET;
        a.sin_addr.s_addr = INADDR_ANY;
        a.sin_port = htons(uint16_t(port));
        rc = bind(fd, (sockaddr*)&a, sizeof a);
    }
    if (rc < 0 || listen(fd, 1) < 0) {
        std::string e = std::strerror(errno);
        ::close(fd);
        fail("Port " + std::to_string(port) + " nicht verfügbar: " + e);
        return false;
    }
    setNonBlocking(fd);
    listenFd_ = fd;
    state_ = State::Listening;
    return true;
}

bool Connection::connect(const std::string& host, int port) {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    close();
    error_.clear();
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    std::string ps = std::to_string(port);
    int rc = getaddrinfo(host.c_str(), ps.c_str(), &hints, &res);
    if (rc != 0 || !res) {
        fail("Adresse unbekannt: " + std::string(gai_strerror(rc)));
        return false;
    }
    int fd = socket(res->ai_family, SOCK_STREAM, 0);
    if (fd < 0) {
        freeaddrinfo(res);
        fail(std::string("socket: ") + std::strerror(errno));
        return false;
    }
    setNonBlocking(fd);
    rc = ::connect(fd, res->ai_addr, res->ai_addrlen);
    peer_ = addrToString(res->ai_addr);
    freeaddrinfo(res);
    if (rc < 0 && errno != EINPROGRESS) {
        std::string e = std::strerror(errno);
        ::close(fd);
        fail("Verbindung fehlgeschlagen: " + e);
        return false;
    }
    fd_ = fd;
    setNoDelay(fd_);
    state_ = rc == 0 ? State::Connected : State::Connecting;
    lastRecv_ = now();
    return true;
}

void Connection::poll() {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    if (state_ == State::Listening) {
        sockaddr_storage ss{};
        socklen_t len = sizeof ss;
        int c = accept(listenFd_, (sockaddr*)&ss, &len);
        if (c >= 0) {
            setNonBlocking(c);
            setNoDelay(c);
            fd_ = c;
            peer_ = addrToString((sockaddr*)&ss);
            ::close(listenFd_);
            listenFd_ = -1;
            state_ = State::Connected;
            lastRecv_ = now();
        }
        return;
    }
    if (state_ == State::Connecting) {
        pollfd p{fd_, POLLOUT, 0};
        if (::poll(&p, 1, 0) > 0) {
            int err = 0;
            socklen_t len = sizeof err;
            getsockopt(fd_, SOL_SOCKET, SO_ERROR, &err, &len);
            if (err) { fail("Verbindung fehlgeschlagen: " + std::string(std::strerror(err))); return; }
            state_ = State::Connected;
            lastRecv_ = now();
        }
        return;
    }
    if (state_ != State::Connected) return;
    flush();
    char buf[4096];
    for (;;) {
        ssize_t n = recv(fd_, buf, sizeof buf, 0);
        if (n > 0) {
            inbuf_.append(buf, size_t(n));
            lastRecv_ = now();
            if (inbuf_.size() > 1 << 20) { fail("Protokollfehler"); return; }
        } else if (n == 0) {
            ::close(fd_);
            fd_ = -1;
            state_ = State::Closed;
            error_ = "Gegner hat die Verbindung getrennt";
            break;
        } else {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                fail("Verbindung verloren: " + std::string(std::strerror(errno)));
            break;
        }
    }
    size_t pos;
    while ((pos = inbuf_.find('\n')) != std::string::npos) {
        std::string line = inbuf_.substr(0, pos);
        if (!line.empty() && line.back() == '\r') line.pop_back();
        inbuf_.erase(0, pos + 1);
        if (!line.empty()) lines_.push_back(line);
    }
}

void Connection::flush() {
    while (!outbuf_.empty() && fd_ >= 0) {
        ssize_t n = ::send(fd_, outbuf_.data(), outbuf_.size(), MSG_NOSIGNAL);
        if (n > 0) {
            outbuf_.erase(0, size_t(n));
        } else {
            if (n < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR)
                fail("Senden fehlgeschlagen: " + std::string(std::strerror(errno)));
            break;
        }
    }
}

void Connection::send(const std::string& line) {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    if (state_ != State::Connected) return;
    outbuf_ += line;
    outbuf_ += '\n';
    flush();
}

bool Connection::nextLine(std::string& out) {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    if (lines_.empty()) return false;
    out = std::move(lines_.front());
    lines_.pop_front();
    return true;
}

void Connection::close() {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    if (state_ == State::Connected) {
        outbuf_ += "BYE\n";
        flush();
    }
    if (fd_ >= 0) ::close(fd_);
    if (listenFd_ >= 0) ::close(listenFd_);
    fd_ = listenFd_ = -1;
    inbuf_.clear();
    outbuf_.clear();
    lines_.clear();
    state_ = State::Idle;
}

double Connection::secondsSinceReceive() const {
#ifdef __ANDROID__
    std::lock_guard<std::recursive_mutex> lock(mu_);
#endif
    return now() - lastRecv_;
}

std::vector<std::string> Connection::localAddresses() {
    std::vector<std::string> out;
    ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0) return out;
    for (ifaddrs* i = ifa; i; i = i->ifa_next) {
        if (!i->ifa_addr || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP)) continue;
        if (i->ifa_addr->sa_family != AF_INET) continue;  // IPv4 ist fuer Menschen leichter abzutippen
        out.push_back(addrToString(i->ifa_addr));
    }
    freeifaddrs(ifa);
    return out;
}

}  // namespace net
