#include "i18n.hpp"
#include "net.hpp"

#include <chrono>
#include <cstring>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <iphlpapi.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace net {

namespace {
double now() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

// ---- Unterschiede zwischen Winsock und BSD-Sockets
//
// Ein Socket bleibt ueberall ein int: Windows vergibt Kennungen, die in 32 Bit
// passen, und INVALID_SOCKET wird dabei zu -1.
#ifdef _WIN32
const int NO_SIGNAL = 0;  // Windows kennt kein SIGPIPE

void startup() {
    static const bool once = [] {
        WSADATA data;
        return WSAStartup(MAKEWORD(2, 2), &data) == 0;
    }();
    (void)once;
}
int lastError() { return WSAGetLastError(); }
bool wouldBlock(int e) { return e == WSAEWOULDBLOCK; }
bool connecting(int e) { return e == WSAEWOULDBLOCK; }
void closeSocket(int fd) { closesocket(SOCKET(fd)); }
void setNonBlocking(int fd) {
    u_long on = 1;
    ioctlsocket(SOCKET(fd), FIONBIO, &on);
}
std::string errorText(int e) {
    wchar_t wide[256];
    DWORD n = FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr, DWORD(e), 0, wide,
                             DWORD(sizeof wide / sizeof *wide), nullptr);
    while (n > 0 && (wide[n - 1] == L'\r' || wide[n - 1] == L'\n' || wide[n - 1] == L' ')) n--;
    char utf8[768];
    int len = n ? WideCharToMultiByte(CP_UTF8, 0, wide, int(n), utf8, int(sizeof utf8), nullptr, nullptr) : 0;
    return len > 0 ? std::string(utf8, size_t(len)) : i18n::tr("Fehler ") + std::to_string(e);
}
std::string resolveError(int rc) { return errorText(rc); }
// Nur ein Programm je Port; SO_REUSEADDR liesse unter Windows ein zweites zu
void claimPort(int fd) {
    int one = 1;
    setsockopt(SOCKET(fd), SOL_SOCKET, SO_EXCLUSIVEADDRUSE, (const char*)&one, sizeof one);
}
// Ist ein nicht-blockierendes connect entschieden? Einen Fehlschlag meldet
// Windows als Ausnahme, nicht als Schreibbereitschaft.
bool connectSettled(int fd) {
    fd_set writable, failed;
    FD_ZERO(&writable);
    FD_ZERO(&failed);
    FD_SET(SOCKET(fd), &writable);
    FD_SET(SOCKET(fd), &failed);
    timeval none{0, 0};
    return select(0, nullptr, &writable, &failed, &none) > 0;
}
// Adresse als Text; inet_ntop gibt es erst ab Vista, getnameinfo schon unter XP
void ntop(int family, const void* addr, char* buf, size_t len) {
    sockaddr_storage ss{};
    int size;
    if (family == AF_INET) {
        auto* a = (sockaddr_in*)&ss;
        a->sin_family = AF_INET;
        std::memcpy(&a->sin_addr, addr, sizeof a->sin_addr);
        size = sizeof *a;
    } else {
        auto* a = (sockaddr_in6*)&ss;
        a->sin6_family = AF_INET6;
        std::memcpy(&a->sin6_addr, addr, sizeof a->sin6_addr);
        size = sizeof *a;
    }
    getnameinfo((const sockaddr*)&ss, size, buf, DWORD(len), nullptr, 0, NI_NUMERICHOST);
}
#else
const int NO_SIGNAL = MSG_NOSIGNAL;

void startup() {}
int lastError() { return errno; }
bool wouldBlock(int e) { return e == EAGAIN || e == EWOULDBLOCK || e == EINTR; }
bool connecting(int e) { return e == EINPROGRESS; }
void closeSocket(int fd) { ::close(fd); }
void setNonBlocking(int fd) { fcntl(fd, F_SETFL, fcntl(fd, F_GETFL, 0) | O_NONBLOCK); }
std::string errorText(int e) { return std::strerror(e); }
std::string resolveError(int rc) { return gai_strerror(rc); }
void claimPort(int fd) {
    int one = 1;
    setsockopt(fd, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
}
bool connectSettled(int fd) {
    pollfd p{fd, POLLOUT, 0};
    return ::poll(&p, 1, 0) > 0;
}
void ntop(int family, const void* addr, char* buf, size_t len) { inet_ntop(family, addr, buf, socklen_t(len)); }
#endif

void setNoDelay(int fd) {
    int one = 1;
    setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, (const char*)&one, sizeof one);
}
std::string addrToString(const sockaddr* sa) {
    char buf[INET6_ADDRSTRLEN] = "?";
    if (sa->sa_family == AF_INET)
        ntop(AF_INET, &((const sockaddr_in*)sa)->sin_addr, buf, sizeof buf);
    else if (sa->sa_family == AF_INET6) {
        auto* a6 = (const sockaddr_in6*)sa;
        if (IN6_IS_ADDR_V4MAPPED(&a6->sin6_addr))
            ntop(AF_INET, &a6->sin6_addr.s6_addr[12], buf, sizeof buf);
        else
            ntop(AF_INET6, &a6->sin6_addr, buf, sizeof buf);
    }
    return buf;
}
}  // namespace

void Connection::fail(const std::string& msg) {
    error_ = msg;
    if (fd_ >= 0) closeSocket(fd_);
    if (listenFd_ >= 0) closeSocket(listenFd_);
    fd_ = listenFd_ = -1;
    state_ = State::Failed;
}

bool Connection::host(int port) {
    close();
    error_.clear();
    startup();
    // Dual-Stack-Socket: nimmt IPv6 und IPv4 an. Wo es den nicht gibt (Windows
    // XP), bliebe ein reiner IPv6-Socket fuer IPv4-Gegner unerreichbar; dann IPv4.
    int fd = int(socket(AF_INET6, SOCK_STREAM, 0));
    bool v6 = fd >= 0;
    int zero = 0;
    if (v6 && setsockopt(fd, IPPROTO_IPV6, IPV6_V6ONLY, (const char*)&zero, sizeof zero) != 0) {
        closeSocket(fd);
        v6 = false;
    }
    if (!v6) fd = int(socket(AF_INET, SOCK_STREAM, 0));
    if (fd < 0) { fail("socket: " + errorText(lastError())); return false; }
    claimPort(fd);
    int rc;
    if (v6) {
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
        std::string e = errorText(lastError());
        closeSocket(fd);
        fail("Port " + std::to_string(port) + i18n::tr(" nicht verfügbar: ") + e);
        return false;
    }
    setNonBlocking(fd);
    listenFd_ = fd;
    state_ = State::Listening;
    return true;
}

bool Connection::connect(const std::string& host, int port) {
    close();
    error_.clear();
    startup();
    addrinfo hints{}, *res = nullptr;
    hints.ai_family = AF_UNSPEC;
    hints.ai_socktype = SOCK_STREAM;
    std::string ps = std::to_string(port);
    int rc = getaddrinfo(host.c_str(), ps.c_str(), &hints, &res);
    if (rc != 0 || !res) {
        fail(i18n::tr("Adresse unbekannt: ") + resolveError(rc));
        return false;
    }
    int fd = int(socket(res->ai_family, SOCK_STREAM, 0));
    if (fd < 0) {
        int e = lastError();
        freeaddrinfo(res);
        fail("socket: " + errorText(e));
        return false;
    }
    setNonBlocking(fd);
    rc = ::connect(fd, res->ai_addr, socklen_t(res->ai_addrlen));
    int err = rc < 0 ? lastError() : 0;
    peer_ = addrToString(res->ai_addr);
    freeaddrinfo(res);
    if (rc < 0 && !connecting(err)) {
        std::string e = errorText(err);
        closeSocket(fd);
        fail(i18n::tr("Verbindung fehlgeschlagen: ") + e);
        return false;
    }
    fd_ = fd;
    setNoDelay(fd_);
    state_ = rc == 0 ? State::Connected : State::Connecting;
    lastRecv_ = now();
    return true;
}

void Connection::poll() {
    if (state_ == State::Listening) {
        sockaddr_storage ss{};
        socklen_t len = sizeof ss;
        int c = int(accept(listenFd_, (sockaddr*)&ss, &len));
        if (c >= 0) {
            setNonBlocking(c);
            setNoDelay(c);
            fd_ = c;
            peer_ = addrToString((sockaddr*)&ss);
            closeSocket(listenFd_);
            listenFd_ = -1;
            state_ = State::Connected;
            lastRecv_ = now();
        }
        return;
    }
    if (state_ == State::Connecting) {
        if (connectSettled(fd_)) {
            int err = 0;
            socklen_t len = sizeof err;
            getsockopt(fd_, SOL_SOCKET, SO_ERROR, (char*)&err, &len);
            if (err) { fail(i18n::tr("Verbindung fehlgeschlagen: ") + errorText(err)); return; }
            state_ = State::Connected;
            lastRecv_ = now();
        }
        return;
    }
    if (state_ != State::Connected) return;
    flush();
    char buf[4096];
    for (;;) {
        int n = int(recv(fd_, buf, sizeof buf, 0));
        if (n > 0) {
            inbuf_.append(buf, size_t(n));
            lastRecv_ = now();
            if (inbuf_.size() > 1 << 20) { fail(i18n::tr("Protokollfehler")); return; }
        } else if (n == 0) {
            closeSocket(fd_);
            fd_ = -1;
            state_ = State::Closed;
            error_ = i18n::tr("Gegner hat die Verbindung getrennt");
            break;
        } else {
            if (int e = lastError(); !wouldBlock(e)) fail(i18n::tr("Verbindung verloren: ") + errorText(e));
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
        int n = int(::send(fd_, outbuf_.data(), int(outbuf_.size()), NO_SIGNAL));
        if (n > 0) {
            outbuf_.erase(0, size_t(n));
        } else {
            if (int e = lastError(); n < 0 && !wouldBlock(e)) fail(i18n::tr("Senden fehlgeschlagen: ") + errorText(e));
            break;
        }
    }
}

void Connection::send(const std::string& line) {
    if (state_ != State::Connected) return;
    outbuf_ += line;
    outbuf_ += '\n';
    flush();
}

bool Connection::nextLine(std::string& out) {
    if (lines_.empty()) return false;
    out = std::move(lines_.front());
    lines_.pop_front();
    return true;
}

void Connection::close() {
    if (state_ == State::Connected) {
        outbuf_ += "BYE\n";
        flush();
    }
    if (fd_ >= 0) closeSocket(fd_);
    if (listenFd_ >= 0) closeSocket(listenFd_);
    fd_ = listenFd_ = -1;
    inbuf_.clear();
    outbuf_.clear();
    lines_.clear();
    state_ = State::Idle;
}

double Connection::secondsSinceReceive() const { return now() - lastRecv_; }

std::vector<std::string> Connection::localAddresses() {
    std::vector<std::string> out;
    startup();
#ifdef _WIN32
    std::vector<char> buf(16 * 1024);
    ULONG size = ULONG(buf.size());
    const ULONG flags = GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER;
    ULONG rc = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size);
    if (rc == ERROR_BUFFER_OVERFLOW) {
        buf.resize(size);
        rc = GetAdaptersAddresses(AF_INET, flags, nullptr, (IP_ADAPTER_ADDRESSES*)buf.data(), &size);
    }
    if (rc != NO_ERROR) return out;
    for (auto* a = (IP_ADAPTER_ADDRESSES*)buf.data(); a; a = a->Next) {
        if (a->OperStatus != IfOperStatusUp || a->IfType == IF_TYPE_SOFTWARE_LOOPBACK) continue;
        for (auto* u = a->FirstUnicastAddress; u; u = u->Next) out.push_back(addrToString(u->Address.lpSockaddr));
    }
#else
    ifaddrs* ifa = nullptr;
    if (getifaddrs(&ifa) != 0) return out;
    for (ifaddrs* i = ifa; i; i = i->ifa_next) {
        if (!i->ifa_addr || (i->ifa_flags & IFF_LOOPBACK) || !(i->ifa_flags & IFF_UP)) continue;
        if (i->ifa_addr->sa_family != AF_INET) continue;  // IPv4 ist fuer Menschen leichter abzutippen
        out.push_back(addrToString(i->ifa_addr));
    }
    freeifaddrs(ifa);
#endif
    return out;
}

}  // namespace net
