#include "grasper_bridge/tcp_client.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <thread>

namespace grasper_bridge
{

namespace
{
constexpr int kConnectTimeoutMs = 2500;
constexpr int kReadPollTimeoutMs = 500;
}  // namespace

TcpClient::TcpClient(
  std::string host, uint16_t port,
  double reconnect_backoff_initial_s, double reconnect_backoff_max_s)
: host_(std::move(host)),
  port_(port),
  backoff_initial_s_(reconnect_backoff_initial_s),
  backoff_max_s_(reconnect_backoff_max_s)
{
}

TcpClient::~TcpClient()
{
  stop();
}

void TcpClient::start()
{
  if (running_.exchange(true)) {
    return;
  }
  worker_ = std::thread(&TcpClient::run, this);
}

void TcpClient::stop()
{
  if (!running_.exchange(false)) {
    return;
  }
  {
    std::lock_guard<std::mutex> lock(socket_mutex_);
    closeSocketLocked();
  }
  if (worker_.joinable()) {
    worker_.join();
  }
}

bool TcpClient::isConnected() const
{
  return connected_.load();
}

void TcpClient::setLineCallback(LineCallback cb)
{
  line_cb_ = std::move(cb);
}

void TcpClient::setConnectionCallback(ConnectionCallback cb)
{
  connection_cb_ = std::move(cb);
}

void TcpClient::closeSocketLocked()
{
  if (socket_fd_ >= 0) {
    ::close(socket_fd_);
    socket_fd_ = -1;
  }
}

bool TcpClient::sendLine(const std::string & line)
{
  std::lock_guard<std::mutex> lock(socket_mutex_);
  if (socket_fd_ < 0) {
    return false;
  }
  const std::string framed = line + "\n";
  size_t sent = 0;
  while (sent < framed.size()) {
    const ssize_t n = ::send(socket_fd_, framed.data() + sent, framed.size() - sent, MSG_NOSIGNAL);
    if (n <= 0) {
      return false;
    }
    sent += static_cast<size_t>(n);
  }
  return true;
}

int TcpClient::tryConnect()
{
  const int fd = ::socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) {
    return -1;
  }

  sockaddr_in addr{};
  addr.sin_family = AF_INET;
  addr.sin_port = htons(port_);
  if (::inet_pton(AF_INET, host_.c_str(), &addr.sin_addr) != 1) {
    ::close(fd);
    return -1;
  }

  // Non-blocking connect so an unreachable host fails fast (a plain
  // blocking connect() can hang for the OS default of ~2 minutes).
  const int flags = ::fcntl(fd, F_GETFL, 0);
  ::fcntl(fd, F_SETFL, flags | O_NONBLOCK);

  const int rc = ::connect(fd, reinterpret_cast<sockaddr *>(&addr), sizeof(addr));
  if (rc < 0 && errno != EINPROGRESS) {
    ::close(fd);
    return -1;
  }

  if (rc != 0) {
    pollfd pfd{};
    pfd.fd = fd;
    pfd.events = POLLOUT;
    const int poll_rc = ::poll(&pfd, 1, kConnectTimeoutMs);
    if (poll_rc <= 0) {
      ::close(fd);
      return -1;
    }
    int so_error = 0;
    socklen_t len = sizeof(so_error);
    ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &so_error, &len);
    if (so_error != 0) {
      ::close(fd);
      return -1;
    }
  }

  // Back to blocking mode for the reader loop (which itself uses poll()
  // with a timeout, so this never hangs indefinitely).
  ::fcntl(fd, F_SETFL, flags);

  int one = 1;
  ::setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof(one));

  return fd;
}

void TcpClient::run()
{
  double backoff_s = backoff_initial_s_;

  while (running_.load()) {
    const int fd = tryConnect();
    if (fd < 0) {
      std::this_thread::sleep_for(std::chrono::duration<double>(backoff_s));
      backoff_s = std::min(backoff_s * 2.0, backoff_max_s_);
      continue;
    }

    backoff_s = backoff_initial_s_;
    {
      std::lock_guard<std::mutex> lock(socket_mutex_);
      socket_fd_ = fd;
    }
    connected_.store(true);
    if (connection_cb_) {
      connection_cb_(true);
    }

    std::string buffer;
    char chunk[512];
    while (running_.load()) {
      pollfd pfd{};
      pfd.fd = fd;
      pfd.events = POLLIN;
      const int poll_rc = ::poll(&pfd, 1, kReadPollTimeoutMs);
      if (poll_rc < 0) {
        break;
      }
      if (poll_rc == 0) {
        continue;
      }
      if (pfd.revents & (POLLERR | POLLHUP)) {
        break;
      }
      const ssize_t n = ::recv(fd, chunk, sizeof(chunk), 0);
      if (n <= 0) {
        break;
      }
      buffer.append(chunk, static_cast<size_t>(n));

      // TCP is a byte stream: a single recv() may deliver a partial line
      // or several lines concatenated. Split on '\n' and keep any
      // trailing partial line buffered for the next read.
      size_t newline_pos;
      while ((newline_pos = buffer.find('\n')) != std::string::npos) {
        std::string line = buffer.substr(0, newline_pos);
        if (!line.empty() && line.back() == '\r') {
          line.pop_back();
        }
        buffer.erase(0, newline_pos + 1);
        if (!line.empty() && line_cb_) {
          line_cb_(line);
        }
      }
    }

    {
      std::lock_guard<std::mutex> lock(socket_mutex_);
      closeSocketLocked();
    }
    connected_.store(false);
    if (connection_cb_) {
      connection_cb_(false);
    }
  }
}

}  // namespace grasper_bridge
