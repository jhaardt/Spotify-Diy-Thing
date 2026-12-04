#ifndef YIELDING_CLIENT_H
#define YIELDING_CLIENT_H

#include <Client.h>

// ----------------------------------------------------------------------------
// Wraps the TLS client so waiting for the network sleeps instead of spinning.
//
// SpotifyArduino waits for responses through Stream::timedRead() and
// `while (connected) { available(); yield(); }` loops. Both busy-poll: yield()
// never lets lower-priority tasks run. On core 0 that starved IDLE0 and tripped
// the task watchdog on any reply slower than 5 s; on core 1 it took CPU from
// loop() for the whole wait. Here, "no data yet" blocks for 1 ms instead.
//
// Stream::setTimeout() is not virtual, so the library's setTimeout() call only
// sets this wrapper's read timeout. Set the inner client's own timeout
// (connect / socket) on it directly.
// ----------------------------------------------------------------------------

class YieldingClient : public Client
{
public:
  explicit YieldingClient(Client &inner) : inner(inner) {}

  int connect(IPAddress ip, uint16_t port) override { return inner.connect(ip, port); }
  int connect(const char *host, uint16_t port) override { return inner.connect(host, port); }
  size_t write(uint8_t b) override { return inner.write(b); }
  size_t write(const uint8_t *buf, size_t size) override { return inner.write(buf, size); }

  int available() override
  {
    int n = inner.available();
    if (n <= 0)
      idle();
    return n;
  }

  int read() override
  {
    int c = inner.read();
    if (c < 0)
      idle();
    return c;
  }

  int read(uint8_t *buf, size_t size) override
  {
    int n = inner.read(buf, size);
    if (n <= 0)
      idle();
    return n;
  }

  int peek() override { return inner.peek(); }
  void flush() override { inner.flush(); }
  void stop() override { inner.stop(); }
  uint8_t connected() override { return inner.connected(); }
  operator bool() override { return (bool)inner; }

private:
  Client &inner;

  static void idle()
  {
    vTaskDelay(1); // one tick: lets IDLE and every other task run
  }
};

#endif
