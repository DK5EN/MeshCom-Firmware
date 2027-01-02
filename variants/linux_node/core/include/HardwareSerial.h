// Serial ports. Serial is the node's console on stdin/stdout. Serial1 and Serial2 are a file, fifo or
// terminal named by --serial1= / --serial2= (for example a GPS feed); without one they stay silent.
#pragma once
#include <stdint.h>
#include <string>
#include "Stream.h"

#define SERIAL_8N1 0x800001c

class HardwareSerial : public Stream {
  public:
    explicit HardwareSerial(int uart_nr) : _nr(uart_nr) {}
    void begin(unsigned long baud = 0, uint32_t config = SERIAL_8N1, int8_t rxPin = -1, int8_t txPin = -1,
               bool invert = false, unsigned long timeout_ms = 20000UL, uint8_t rxfifo_full_thrhd = 112);
    void end(bool fullyTerminate = true);
    void updateBaudRate(unsigned long baud);
    void setRxBufferSize(size_t) {}
    size_t setTxBufferSize(size_t) { return 0; }  // 0: no send buffer of the driver, writes go out at once
    void setDebugOutput(bool) {}
    void setPins(int8_t, int8_t, int8_t = -1, int8_t = -1) {}
    uint32_t baudRate() { return 115200; }
    int available() override;
    int availableForWrite() override { return 4096; }
    int peek() override;
    int read() override;
    size_t read(uint8_t *buffer, size_t size);
    size_t readBytes(uint8_t *buffer, size_t length) override { return read(buffer, length); }
    size_t readBytes(char *buffer, size_t length) override { return read((uint8_t *)buffer, length); }
    void flush() override;
    void flush(bool) { flush(); }
    size_t write(uint8_t c) override;
    size_t write(const uint8_t *buffer, size_t size) override;
    using Print::write;
    operator bool() const { return true; }

    void before_restart();      // console: a line that is still held goes back to the file it came from

  private:
    bool fill();
    void open_port();
    void set_speed();
    int _nr;
    unsigned long _baud = 0, _tried = 0;       // the speed asked for, 0 = not begun; the last try to open, in ms
    bool _device = false, _file = false;       // both false: a fifo
    static bool _missing[3];                   // by port: could not be opened or is lost, no byte since
    static off_t _at[3];                       // by port: where a file is read next, -1 = never opened
    int _in = -1, _out = -1;
    int _peeked = -1;
    std::string _held;          // console: a line that starts with "@", while collected and while held
    uint64_t _held_ms = 0;      // console: the time the held line is read at
    long _held_bytes = 0;       // console: the bytes of the input the held line took, 0 once its last byte is read
    bool _line_start = true;    // console: the next byte of the input starts a line
};

extern HardwareSerial Serial;
extern HardwareSerial Serial1;
extern HardwareSerial Serial2;
