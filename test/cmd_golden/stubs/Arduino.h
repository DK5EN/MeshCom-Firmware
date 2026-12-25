// Arduino.h of the command golden rig (CMD-TABLE-01): test/support/Arduino.h plus what src/command_functions.cpp and
// src/commands/ need on top: Print/Stream, a logged delay(), GPIO, the ESP object.
#pragma once

#define delay mc_support_delay_   // the support version is silent; the rig logs it
#include "../../support/Arduino.h"
#undef delay

#include "rig_log.h"
#include "rig_decls.h"

void delay(unsigned long ms);
void digitalWrite(int pin, int val);
int digitalRead(int pin);
void pinMode(int pin, int mode);

#ifndef OUTPUT
#define INPUT 0
#define OUTPUT 1
#define INPUT_PULLUP 2
#endif

class Print
{
public:
    virtual ~Print() {}
    virtual size_t write(uint8_t c) = 0;
    virtual size_t write(const uint8_t *buf, size_t n)
    {
        for (size_t i = 0; i < n; i++)
            write(buf[i]);
        return n;
    }
    size_t write(const char *s) { return write((const uint8_t *)s, strlen(s)); }
    size_t print(const char *s) { return write(s ? s : ""); }
    size_t print(const String &s) { return write(s.c_str()); }
    size_t print(char c) { return write((uint8_t)c); }
    size_t print(int v) { return print(String(v)); }
    size_t println(const char *s = "") { return print(s) + print("\r\n"); }
    size_t println(const String &s) { return println(s.c_str()); }
    size_t printf(const char *fmt, ...) __attribute__((format(printf, 2, 3)));
};

class Stream : public Print
{
public:
    virtual int available() = 0;
    virtual int read() = 0;
    virtual int peek() = 0;
    virtual void flush() {}
};

#if defined(ESP32)
struct EspClass
{
    uint32_t getFreeHeap() { return 100000; }
    uint32_t getMinFreeHeap() { return 90000; }
    uint32_t getMaxAllocHeap() { return 80000; }
    void restart();
};
extern EspClass ESP;
#if CONFIG_IDF_TARGET_ESP32S3
static const uint8_t SS = 10, MOSI = 11, MISO = 13, SCK = 12;
#else
static const uint8_t SS = 18, MOSI = 27, MISO = 19, SCK = 5, LORA_IO0 = 26, LORA_IO1 = 33, LORA_IO2 = 32;   // T-Beam
#endif
#include "esp32c/esp_stub.h"
#endif

#if defined(NRF52_SERIES)
class RigSerial : public Stream   // same channel as the ESP32's MSerial
{
public:
    size_t write(uint8_t c) override { rigText("ser", (const char *)&c, 1); return 1; }
    size_t write(const uint8_t *b, size_t n) override { rigText("ser", (const char *)b, n); return n; }
    int available() override { return 0; }
    int read() override { return -1; }
    int peek() override { return -1; }
    operator bool() { return true; }
};
extern RigSerial rigSerial;
#define Serial rigSerial
void NVIC_SystemReset(void);
// pins as in variants/wiscore_rak4631/variant.h
static const uint8_t WB_IO1 = 17, WB_IO2 = 34, WB_IO5 = 9, WB_IO6 = 10, SS = 26, SCK = 3, MISO = 29, MOSI = 30;
#endif
#if defined(ESP32)
uint32_t getCpuFrequencyMhz();
#endif
