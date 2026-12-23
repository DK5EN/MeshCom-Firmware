// LOG-FORMAT-01: capture of the neighbour matrix's nbr.rec lines in a native suite.
//
// Include it before ../../src/nbr_matrix.cpp. From there on every mlog() of the
// translation unit goes through the real formatter to g_nbr_capture, turned
// back into the "[NBR]|KIND|v1|v2..." line the suites and recordings state. The
// matrix switch (nbrLogOn) stays the suite's business.
//
// A suite that gets the lines from elsewhere (Serial) defines
// NBR_LOG_CONVERT_ONLY and only uses nbrOldLine().
#pragma once

#include <mesh_log.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>

// Names per kind in the order the firmware writes them (docs/nbr-logformat.md,
// NBR_FIELDS in tools/meshlog/reader.py). The third name of DROP depends on why.
inline const char *nbrLogNames(const std::string &kind)
{
    static const char *const table[][2] = {
        {"EDGE", "up src dst type rssi cnt snr"},
        {"ME", "up src type rssi cnt snr"},
        {"CUT", "up ntok kept path"},
        {"DROP", "up why path"},
        {"EVICT", "up idx old new"},
        {"EVICT-E", "up src dst"},
        {"EVICT-H", "up old new"},
        {"EVICT-X", "up old new"},
        {"POS", "up call lat lon mesh hw"},
        {"SNAP", "up call rows maxrows cells"},
        {"ROW", "up idx call rowflags age hearers verdict meshneed"},
        {"ENDSNAP", "up"},
        {"NEED", "up msg type class need alone slot inferred"},
        {"CANCEL?", "up msg type relayer before after inferred"},
        {"CANCEL", "up msg type relayer before after inferred"},
        {"REFUSE", "up msg type relayer alone"},
        {"SYM", "up msg role stn ref snr"},
        {"ECHO", "up msg first second"},
        {"GW", "up call set why"},
        {"CHECK", "up rows edges extra missing bad dup_edges"},
        {"RPT", "up src stn snr res"},
        {"RPTSUM", "up src heard k full applied"},
        {"RPTTX", "up len text"},
    };
    for (const auto &row : table)
        if (kind == row[0])
            return row[1];
    return nullptr;
}

// "~1 <up> <n> D nbr.rec kind=K a=1 b=2" -> "[NBR]|K|1|2". A line with another
// level or event, an unknown kind, or another name, order or count comes back as
// it is, so that no expected "[NBR]|..." matches it.
inline std::string nbrOldLine(std::string line)
{
    while (!line.empty() && line.back() == '\n')
        line.pop_back();
    const std::string head = " D nbr.rec kind=";
    const size_t at = line.find(head);
    if (line.compare(0, 3, "~1 ") != 0 || at == std::string::npos || line.find(' ', 3) == std::string::npos ||
        line.find(' ', line.find(' ', 3) + 1) != at)
        return line;

    size_t pos = at + head.size();
    size_t end = line.find(' ', pos);
    if (end == std::string::npos)
        end = line.size();
    const std::string kind = line.substr(pos, end - pos);
    const char *names = nbrLogNames(kind);
    if (!names)
        return line;
    pos = end;

    std::string out = "[NBR]|" + kind;
    std::string why;
    std::string rest = names;
    while (!rest.empty())
    {
        const size_t cut = rest.find(' ');
        std::string name = rest.substr(0, cut);
        rest = (cut == std::string::npos) ? "" : rest.substr(cut + 1);
        if (kind == "DROP" && name == "path")
            name = (why == "RPT") ? "src" : (why == "SYMBUF") ? "n" : "path";

        const std::string key = " " + name + "=";
        if (line.compare(pos, key.size(), key) != 0)
            return line;
        pos += key.size();

        std::string value;
        if (name == "text") // quoted, last
        {
            if (line.size() < pos + 2 || line[pos] != '"' || line.back() != '"')
                return line;
            for (size_t i = pos + 1; i + 1 < line.size(); i++)
            {
                if (line[i] == '\\' && i + 2 < line.size() && (line[i + 1] == '"' || line[i + 1] == '\\'))
                    i++;
                value += line[i];
            }
            pos = line.size();
        }
        else
        {
            end = line.find(' ', pos);
            if (end == std::string::npos)
                end = line.size();
            value = line.substr(pos, end - pos);
            pos = end;
        }
        if (name == "why")
            why = value;
        out += "|" + value;
    }
    return (pos == line.size()) ? out : line;
}

#ifndef NBR_LOG_CONVERT_ONLY

typedef void (*NbrCaptureFn)(const char *line);
inline NbrCaptureFn g_nbr_capture = nullptr;

inline void nbrCaptureMlog(char level, const char *fmt, ...) __attribute__((format(printf, 2, 3)));
inline void nbrCaptureMlog(char level, const char *fmt, ...)
{
    if (!g_nbr_capture)
        return;
    char line[MLOG_LINE_MAX + 1];
    va_list ap;
    va_start(ap, fmt);
    line[mlogFormatLine(line, MLOG_LINE_MAX, millis(), 0, level, fmt, ap)] = 0;
    va_end(ap);
    const std::string old = nbrOldLine(line);
    // A line that does not convert would slip through every "must not appear" assertion: stop the suite.
    if (old.compare(0, 6, "[NBR]|") != 0)
    {
        fprintf(stderr, "nbr_log_capture: not a known nbr.rec line: %s", line);
        abort();
    }
    g_nbr_capture(old.c_str());
}

#define mlog(...) nbrCaptureMlog(__VA_ARGS__)

#endif // NBR_LOG_CONVERT_ONLY
