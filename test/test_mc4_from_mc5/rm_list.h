// The RM command list for test_main.cpp. Its own translation unit: rm_commands.h includes meshcom_settings.h, which cannot share a
// translation unit with the firmware encoder's stubs of test_main.cpp (two different s_meshcom_settings).
#pragma once

#include <stddef.h>
#include <stdint.h>

const char *rmListName(uint8_t no); // command of this number, NULL when there is none
size_t rmListCount();               // commands in RM_COMMAND_LIST
bool rmListIsSync(uint8_t no);
