#ifndef GRASPER_BRIDGE__TCP_CLIENT_HPP_
#define GRASPER_BRIDGE__TCP_CLIENT_HPP_

#include <atomic>
#include <functional>
#include <mutex>
#include <string>
#include <thread>

namespace grasper_bridge
{

// A minimal reconnecting TCP client for newline-delimited text protocols.
//
// The ESP32 firmware is the TCP *server*; this class is the *client*, since
// the ROS2 host is better positioned to handle reconnect/backoff logic than
// the microcontroller. A dedicated background thread owns the socket for
// both connecting and reading; sendLine() may be called from any thread.
class TcpClient
{
public:
  using LineCallback = std::function<void(const std::string & line)>;
  using ConnectionCallback = std::function<void(bool connected)>;

  TcpClient(
    std::string host, uint16_t port,
    double reconnect_backoff_initial_s, double reconnect_backoff_max_s);
  ~TcpClient();

  TcpClient(const TcpClient &) = delete;
  TcpClient & operator=(const TcpClient &) = delete;

  // Starts the background connect/read thread. Safe to call once.
  void start();

  // Stops the background thread and closes the socket.
  void stop();

  // Sends a single line (a trailing '\n' is appended automatically).
  // Returns false if not currently connected or the write failed.
  bool sendLine(const std::string & line);

  bool isConnected() const;

  void setLineCallback(LineCallback cb);
  void setConnectionCallback(ConnectionCallback cb);

private:
  void run();
  // Attempts a single non-blocking connect with a short timeout.
  // Returns the connected socket fd, or -1 on failure.
  int tryConnect();
  void closeSocketLocked();

  std::string host_;
  uint16_t port_;
  double backoff_initial_s_;
  double backoff_max_s_;

  std::thread worker_;
  std::atomic<bool> running_{false};
  std::atomic<bool> connected_{false};

  mutable std::mutex socket_mutex_;
  int socket_fd_{-1};

  LineCallback line_cb_;
  ConnectionCallback connection_cb_;
};

}  // namespace grasper_bridge

#endif  // GRASPER_BRIDGE__TCP_CLIENT_HPP_
