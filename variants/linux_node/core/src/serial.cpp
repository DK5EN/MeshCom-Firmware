// Serial on Linux: the console on stdin/stdout, the other ports on a path from the node's settings.
#include "Arduino.h"

#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <poll.h>
#include <set>
#include <string>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>

HardwareSerial Serial(0);
HardwareSerial Serial1(1);
HardwareSerial Serial2(2);
bool HardwareSerial::_missing[3];
off_t HardwareSerial::_at[3] = {-1, -1, -1};

// A real serial line (a GPS receiver on /dev/ttyUSB0) carries bytes as they are, at the speed begin() names.
// Without this the terminal driver would echo them back and change line ends. A speed that the line does not take,
// or that has no name here, is named once; the node goes on with the line as it is.
void HardwareSerial::set_speed() {
    static const struct { unsigned long baud; speed_t speed; } speeds[] = {
        {1200, B1200}, {2400, B2400}, {4800, B4800}, {9600, B9600}, {19200, B19200}, {38400, B38400}, {57600, B57600},
        {115200, B115200}, {230400, B230400}, {460800, B460800}};
    termios line;
    if (tcgetattr(_in, &line) != 0) return;  // no terminal: a file, a fifo; or gone again, fill() sees that
    cfmakeraw(&line);
    bool known = false;
    for (const auto &s : speeds)
        if (s.baud == _baud) known = cfsetspeed(&line, s.speed) == 0;
    static std::set<std::pair<int, unsigned long>> named;
    if ((tcsetattr(_in, TCSANOW, &line) != 0 || !known) && named.insert({_nr, _baud}).second)
        fprintf(stderr, "node: serial%d=%s: cannot be set to %lu baud\n", _nr,
                port_conf(("serial" + std::to_string(_nr)).c_str(), ""), _baud);
}

void HardwareSerial::begin(unsigned long baud, uint32_t, int8_t, int8_t, bool, unsigned long, uint8_t) {
    if (_nr == 0) {  // the console keeps the settings of the terminal it was started in
        _in = STDIN_FILENO;
        _out = STDOUT_FILENO;
        return;
    }
    if (_in >= 0 || _baud != 0) return;  // open, or not there: fill() tries again
    _baud = baud;
    open_port();
}

// A port that is not there, at the start or after a receiver was unplugged, is tried once a second by fill().
void HardwareSerial::open_port() {
    _tried = millis();
    const char *path = port_conf(("serial" + std::to_string(_nr)).c_str(), "");
    if (!*path) return;
    _in = open(path, O_RDONLY | O_NONBLOCK | O_NOCTTY);
    // Only a line (a character device) has another side that takes what is written, so it is opened once more,
    // both ways. A fifo or a file is a feed to read: a fifo opened for writing too would hand the node its own
    // bytes back. What is open says which it is, not the path: a receiver can come at any moment.
    struct stat st = {};
    _device = _in >= 0 && fstat(_in, &st) == 0 && S_ISCHR(st.st_mode);
    if (const int first = _in; _device) {
        _in = _out = open(("/proc/self/fd/" + std::to_string(first)).c_str(), O_RDWR | O_NONBLOCK | O_NOCTTY);
        close(first);
    }
    // A file, which a board does not have, keeps what came before the node and while nobody read. The first open
    // starts at its end, each later one where the port was read last, but not more than 64 KB before the end.
    _file = S_ISREG(st.st_mode);
    if (_at[_nr] < 0) _at[_nr] = st.st_size;  // 0 when it is not there yet
    if (_file) _at[_nr] = std::clamp<off_t>(_at[_nr], std::max<off_t>(0, st.st_size - 65536), st.st_size);
    if (_in >= 0) set_speed();
    else if (!_missing[_nr])  // said once; the node goes on without it
        fprintf(stderr, "node: serial%d=%s: %s\n", _nr, path, strerror(errno));
    _missing[_nr] |= _in < 0;  // until a byte comes: one that opens and ends at once is as good as not there
}

// A receiver was told to go on at another speed; a line that is opened again gets this one, too.
void HardwareSerial::updateBaudRate(unsigned long baud) {
    _baud = baud;
    if (_in >= 0) set_speed();
}

void HardwareSerial::end(bool) {
    if (_nr != 0 && _in >= 0) close(_in);
    _in = _out = _peeked = -1;
    _baud = 0;  // not opened again
}

// Takes one waiting byte into _peeked, never blocks.
// The console only: a line "@<ms> <text>" is collected whole and held until the clock shows <ms>
// (port_air_us()); then <text> and the line end are handed out as if typed. Lines behind it wait too.
bool HardwareSerial::fill() {
    if (_peeked >= 0) return true;
    if (_in < 0 && _baud != 0 && millis() - _tried >= 1000) open_port();
    if (_in < 0) return false;
    while (_held.empty() || _held.back() != '\n') {  // no whole line is held: the next byte of the input
        pollfd p{_in, POLLIN, 0};
        uint8_t c;
        if (poll(&p, 1, 0) <= 0) return false;
        ssize_t got = _file ? pread(_in, &c, 1, _at[_nr]) : ::read(_in, &c, 1);
        if (_file && got == 1) _at[_nr]++;
        if (got != 1 && _device && (p.revents & POLLHUP)) {  // the receiver was unplugged
            if (!_missing[_nr]) fprintf(stderr, "node: serial%d: lost, opening it again\n", _nr);
            close(_in);
            _in = _out = -1;
            _missing[_nr] = true;
        }
        if (got != 1) return false;  // the end of a file, or a fifo nobody writes to: for now
        if (_missing[_nr]) fprintf(stderr, "node: serial%d: opened\n", _nr);
        _missing[_nr] = false;
        if (_nr != 0 || (_held.empty() && !(_line_start && c == '@'))) {
            _line_start = c == '\n';
            _peeked = c;
            return true;
        }
        _held += (char)c;
        if (c != '\n') continue;
        size_t blank = _held.find_first_not_of("0123456789", 1);
        if (blank == 1 || _held[blank] != ' ') break;  // no "<digits><blank>": the firmware's line, as it is
        // Under a simulated clock the same input must give the same run: a file is whole before the
        // first read, a pipe or a terminal is written while the node runs.
        struct stat st;
        if (port_clock_is_sim() && !(fstat(_in, &st) == 0 && S_ISREG(st.st_mode))) {
            fputs("node: a console line with a time needs a file as standard input under a simulated clock\n",
                  stderr);
            exit(70);
        }
        _held_ms = strtoull(_held.c_str() + 1, nullptr, 10);
        _held_bytes = (long)_held.size();
        _held.erase(0, blank + 1);
    }
    if (port_air_us() / 1000 < _held_ms) return false;
    _peeked = (uint8_t)_held[0];
    _held.erase(0, 1);
    return true;
}

// The new program has the same standard input: it reads the held line again. A pipe or a terminal
// cannot go back, there the line is lost.
void HardwareSerial::before_restart() {
    if (_held_bytes) lseek(_in, -_held_bytes, SEEK_CUR);
}

int HardwareSerial::available() { return fill() ? 1 : 0; }
int HardwareSerial::peek() { return fill() ? _peeked : -1; }

int HardwareSerial::read() {
    if (!fill()) return -1;
    int c = _peeked;
    _peeked = -1;
    if (_held.empty()) _held_bytes = 0;  // the held line's last byte is taken, not only looked at
    return c;
}

size_t HardwareSerial::read(uint8_t *buffer, size_t size) {
    size_t n = 0;
    for (int c; n < size && (c = read()) >= 0; n++) buffer[n] = (uint8_t)c;
    return n;
}

void HardwareSerial::flush() {}

size_t HardwareSerial::write(uint8_t c) { return write(&c, 1); }

size_t HardwareSerial::write(const uint8_t *buffer, size_t size) {
    if (_nr == 0 && _out < 0) _out = STDOUT_FILENO;  // prints before Serial.begin() show as well
    if (_out < 0) return size;
    for (size_t done = 0; done < size;) {
        ssize_t n = ::write(_out, buffer + done, size - done);
        if (n < 0 && errno == EINTR) continue;
        if (n <= 0) break;  // a closed pipe or a full serial line drops output; a full console pipe waits
        done += (size_t)n;
    }
    return size;
}
