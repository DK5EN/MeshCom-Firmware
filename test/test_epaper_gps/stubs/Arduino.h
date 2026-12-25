// test/support/Arduino.h plus what the shared GPS driver needs: two serial ports
// (console and GPS) and recorded FreeRTOS task calls.
#pragma once

#define Serial McSupportSerial
#define delay mcSupportDelay
#include_next <Arduino.h>
#undef Serial
#undef delay

#define SERIAL_8N1 0x800001c

class HardwareSerial : public SerialStub
{
public:
    std::string rx;
    size_t pos = 0;
    int reads = 0;
    unsigned long baud = 0;
    int rxPin = -1, txPin = -1;
    void begin(unsigned long b, uint32_t = 0, int r = -1, int t = -1) { baud = b; rxPin = r; txPin = t; }
    void updateBaudRate(unsigned long b) { baud = b; }
    int available() { return (int)(rx.size() - pos); }
    int read() { reads++; return pos < rx.size() ? (unsigned char)rx[pos++] : -1; }
};
inline HardwareSerial Serial;   // USB console

// ---- FreeRTOS
typedef void *TaskHandle_t;
typedef void (*TaskFunction_t)(void *);
#define configMAX_PRIORITIES 25

struct McTasks
{
    TaskFunction_t fn = nullptr;
    int creates = 0, suspends = 0, resumes = 0;
    uint32_t stack = 0;
    unsigned prio = 0;
    TaskHandle_t last = nullptr;
    bool create_fails = false;
};
inline McTasks mc_tasks;
inline int mc_task_object;

inline int xTaskCreate(TaskFunction_t fn, const char *, uint32_t stack, void *, unsigned prio, TaskHandle_t *handle)
{
    mc_tasks.creates++;
    if (mc_tasks.create_fails)
        return 0;
    mc_tasks.fn = fn;
    mc_tasks.stack = stack;
    mc_tasks.prio = prio;
    *handle = &mc_task_object;
    return 1;
}
inline void vTaskSuspend(TaskHandle_t h) { mc_tasks.suspends++; mc_tasks.last = h; }
inline void vTaskResume(TaskHandle_t h) { mc_tasks.resumes++; mc_tasks.last = h; }

// the task never returns: its delay(1) at the end of a round leaves it
struct McTaskRound {};
inline void delay(unsigned long ms)
{
    if (ms == 1)
        throw McTaskRound();
}
