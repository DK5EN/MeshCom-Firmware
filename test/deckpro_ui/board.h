// What the cases see of the stubbed board (board.cpp).
#pragma once
#include <string>
#include "nbr_matrix.h"
#include "ui_deckpro.h"
#include "ui_deckpro_port.h"
#include "peripheral.h"
#include "loop_functions.h"
#include "loop_functions_extern.h"
#include "gps_functions.h"
#include "time_functions.h"
#include "regex_functions.h"
#include "command_functions.h"
#include "nbr_views.h"
#include "charset_filter.h"
#include "long_text_send.h"
#include "ui_common/ui_view.h"
#include <vector>

extern NbrMatrix nbrMatrix;

extern int g_send_result;           // result of the next sendLongText()
extern std::string g_sent, g_cmds;  // last sent text, commands issued ("a|b|")
extern int g_saves;
extern std::vector<NbrMhView> g_mh;  // MHeard rows nbrMhRows()/nbrMhGet() hand out
extern unsigned long g_unix_clock;
void board_receive(const char *text);  // a message arrives
