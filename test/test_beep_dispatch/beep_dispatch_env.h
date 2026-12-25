// Host stub environment for src/beep.cpp (selected by -D BEEP_DISPATCH_HOST): the board output
// is a recorder, millis() is a settable clock, meshcom_settings holds the fields beep.cpp reads.
#pragma once
#include <stdint.h>
#include <string.h>
#include <vector>

struct aprsMessage
{
    unsigned int msg_id;
    char msg_source_call[21];
    char msg_destination_call[21];
};

struct StubSettings
{
    bool node_beep;
    int  node_beep_alarm;
    int  node_beep_time;
    int  node_beep_emgrp;
    uint8_t node_beep_dm_off;
    uint8_t node_beep_grp_off;
    uint8_t node_beep_mel_dm;
    uint8_t node_beep_mel_grp;
    uint8_t node_beep_mel_alm;
    char node_call[10];
};
extern StubSettings meshcom_settings;

extern uint32_t g_stub_now;
inline uint32_t millis() { return g_stub_now; }
inline void delay(uint32_t) {}

// board output recorder: every output change is one entry, 0 = off
extern std::vector<int> g_out_log;
inline void beepOutTone(uint16_t hz) { g_out_log.push_back(hz); }
inline void beepOutOff() { g_out_log.push_back(0); }

#define BEEP_OUT_PWM 1
