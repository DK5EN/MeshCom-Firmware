// The console command code as text, for suites that check how the firmware source is written (CMD-TABLE-01).
//
// First choice for a new check is a case in test/cmd_golden/corpus/: it runs the command. A text search is for what
// a run cannot show, for example that a value has only one place that writes it.
//
//   command_source()              the interpreter and every file in src/commands/, in one string
//   command_handler("txpower ")   the handler behind that table row; all of them when #if picks one per board
#pragma once

#include <string>

#include <unity.h>

#include "repo_file.h"

// Every file by name: tools/regression_select.py reads these names to know which suites a change can turn red.
// test/golden/command_source.py --self-test compares the list with the directory.
static const char *const COMMAND_SOURCE_FILES[] = {
    "src/command_functions.cpp",
    "src/commands/cmd_aprs.cpp",
    "src/commands/cmd_bench.cpp",
    "src/commands/cmd_common.h",
    "src/commands/cmd_display.cpp",
    "src/commands/cmd_getset.cpp",
    "src/commands/cmd_help.cpp",
    "src/commands/cmd_io.cpp",
    "src/commands/cmd_manage.cpp",
    "src/commands/cmd_mesh.cpp",
    "src/commands/cmd_net.h",
    "src/commands/cmd_network.cpp",
    "src/commands/cmd_position.cpp",
    "src/commands/cmd_radio.cpp",
    "src/commands/cmd_replies.cpp",
    "src/commands/cmd_sensors.cpp",
    "src/commands/cmd_services.cpp",
    "src/commands/cmd_shared.cpp",
    "src/commands/cmd_system.cpp",
    "src/commands/cmd_table.h",
    "src/commands/cmd_toggles.cpp",
};

inline const std::string &command_source()
{
    static std::string all;
    if (all.empty())
        for (const char *f : COMMAND_SOURCE_FILES)
            all += repo_slurp(f) + "\n";
    return all;
}

inline std::string command_handler(const char *name)
{
    const std::string &src = command_source();
    const std::string row = std::string("{\"") + name + "\", ";
    std::string out, seen;
    for (size_t at = src.find(row); at != std::string::npos; at = src.find(row, at + 1))
    {
        const size_t fn = at + row.size();
        const std::string head = "static CmdEnd " + src.substr(fn, src.find('}', fn) - fn) + "(CmdCtx &ctx)\n{";
        if (seen.find(head) != std::string::npos)
            continue;
        seen += head;
        for (size_t def = src.find(head); def != std::string::npos; def = src.find(head, def + 1))
            out += src.substr(def, src.find("\n}\n", def) + 3 - def);
    }
    if (out.empty())
    {
        static char msg[128];
        snprintf(msg, sizeof(msg), "command_source.h: no handler for the command \"%s\"", name);
        TEST_FAIL_MESSAGE(msg);
    }
    return out;
}
