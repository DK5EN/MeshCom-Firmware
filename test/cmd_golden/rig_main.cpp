// cmd_golden rig -- what every console command does, recorded from the real commandAction() (CMD-TABLE-01).
//
// Each corpus line runs four times, each in a forked process: from the console and from the phone, in base state A
// (settings defaults, every flag off) and B (every flag on). The transcript holds, in order, console text (out),
// raw serial text (ser), phone replies (phone, json), every call into the rest of the firmware, then every setting and
// runtime variable that changed.
//
// Corpus line:   [name=value name()=value] --command args
//                name=value   sets a variable or a setting before the run
//                name()=value sets the return value of a stub
//
//   rig <transcript> <corpus file>...        built, run and compared by rig.py

#include <cstdio>
#include <cstring>
#include <csignal>
#include <map>
#include <fstream>
#include <sstream>
#include <string>
#include <sys/wait.h>
#include <unistd.h>
#include <vector>

#include "rig.h"

#include <command_functions.h>
#include <configuration.h>

#if RIG_COVERAGE
extern "C" int __llvm_profile_write_file(void);   // _exit() skips the normal write
#endif

struct Case
{
    std::string text;   // the corpus line as written
    std::string cmd;
    std::vector<std::pair<std::string, std::string>> setup;
};

static std::vector<Case> loadCorpus(int n, char **files)
{
    std::vector<Case> v;
    for (int i = 0; i < n; i++)
    {
        std::ifstream in(files[i]);
        if (!in)
        {
            fprintf(stderr, "cannot read %s\n", files[i]);
            exit(2);
        }
        std::string l;
        while (std::getline(in, l))
        {
            if (l.empty() || l[0] == '#')
                continue;
            Case c;
            c.text = c.cmd = l;
            if (l[0] == '[')
            {
                const size_t e = l.find("] ");
                if (e == std::string::npos)
                {
                    fprintf(stderr, "bad corpus line: %s\n", l.c_str());
                    exit(2);
                }
                c.cmd = l.substr(e + 2);
                std::istringstream s(l.substr(1, e - 1));
                std::string kv;
                while (s >> kv)
                    c.setup.push_back({kv.substr(0, kv.find('=')), kv.substr(kv.find('=') + 1)});
            }
            v.push_back(c);
        }
    }
    return v;
}

static void replaceAll(std::string &s, const std::string &a, const std::string &b)
{
    for (size_t p = 0; (p = s.find(a, p)) != std::string::npos; p += b.size())
        s.replace(p, a.size(), b);
}

static std::map<std::string, std::string> s_before;

static std::string finish()
{
    std::string r = rigLog();
    if (!r.empty() && r.back() != '\n')
        r += "\\\n";
    for (const auto &kv : rigStateSnapshot())
        if (s_before.at(kv.first) != kv.second)
            r += "  = " + kv.first + ": " + s_before.at(kv.first) + " -> " + kv.second + "\n";
    replaceAll(r, SOURCE_VERSION SOURCE_VERSION_SUB, "<VER>");
    replaceAll(r, SOURCE_VERSION " " SOURCE_VERSION_SUB, "<VER>");
    std::string safe;   // plain ASCII: a cut umlaut must not turn the golden into a binary file
    for (unsigned char ch : r)
        if (ch == '\n' || (ch >= 0x20 && ch < 0x7f))
            safe += (char)ch;
        else
        {
            char x[8];
            snprintf(x, sizeof(x), "\\x%02x", ch);
            safe += x;
        }
    return safe;
}

// What an earlier command left on the stack, here always "7": a command that reads behind the end of its text gets
// these digits as a value and shows them in the transcript (CT-3).
__attribute__((noinline)) static void dirtyStack()
{
    volatile char left[8192];
    for (size_t i = 0; i < sizeof(left); i++)
        left[i] = '7';
}

static std::string runChild(const Case &c, bool phone, bool baseB)
{
    rigStateRegisterAll();
    if (baseB)
        rigStateBaseB();
    bool phoneConnected = phone;
    for (const auto &kv : c.setup)
    {
        if (kv.first == "phoneConnected")   // a console line while the app is connected: the reply belongs to the console
        {
            phoneConnected = true;
            continue;
        }
        if (kv.first.size() > 2 && kv.first.substr(kv.first.size() - 2) == "()")
            g_rigReturns[kv.first.substr(0, kv.first.size() - 2)] = atof(kv.second.c_str());
        else if (!rigStateSet(kv.first, kv.second))   // rig.py: an error when no board has it
            return "  not on this board: " + kv.first + "\n";
    }
    mc_test_set_millis(1000000);
    s_before = rigStateSnapshot();
    static char line[1200];
    snprintf(line, sizeof(line), "%s", c.cmd.c_str());
    rigLogClear();
    dirtyStack();
    commandAction(line, phoneConnected ? 1 : 0, phone);
    return finish();
}

static int s_pipe = -1;

[[noreturn]] static void childDone(const std::string &r)
{
    size_t off = 0;
    while (off < r.size())
    {
        const ssize_t n = write(s_pipe, r.data() + off, r.size() - off);
        if (n <= 0)
            break;
        off += (size_t)n;
    }
#if RIG_COVERAGE
    __llvm_profile_write_file();
#endif
    _exit(0);
}

static std::string run(const Case &c, bool phone, bool baseB)
{
    int p[2];
    if (pipe(p) != 0)
    {
        perror("pipe");
        exit(2);
    }
    const pid_t pid = fork();
    if (pid == 0)
    {
        close(p[0]);
        alarm(10);
        s_pipe = p[1];
        g_rigEnd = [] { childDone(finish()); };
        childDone(runChild(c, phone, baseB));
    }
    close(p[1]);
    std::string r;
    char b[4096];
    ssize_t n;
    while ((n = read(p[0], b, sizeof(b))) > 0)
        r.append(b, (size_t)n);
    close(p[0]);
    int st = 0;
    waitpid(pid, &st, 0);
    if (WIFSIGNALED(st))
        r += "  RIG: killed by signal " + std::to_string(WTERMSIG(st)) + "\n";
    else if (WEXITSTATUS(st) != 0)
        r += "  RIG: exit " + std::to_string(WEXITSTATUS(st)) + "\n";
    return r;
}

static std::string transcript(const Case &c)
{
    static const char *names[4] = {"console A", "console B", "phone A", "phone B"};
    std::string t = "### " + c.text + "\n", seen[4];
    for (int i = 0; i < 4; i++)
    {
        seen[i] = run(c, i >= 2, i & 1);
        int same = -1;
        for (int k = 0; k < i && same < 0; k++)
            if (seen[k] == seen[i])
                same = k;
        t += std::string(names[i]) + (same >= 0 ? std::string(": as ") + names[same] + "\n" : ":\n" + seen[i]);
    }
    return t;
}

int main(int argc, char **argv)
{
    if (argc < 3)
        return 2;
    const std::vector<Case> cases = loadCorpus(argc - 2, argv + 2);
    std::ofstream out(argv[1]);
    for (const Case &c : cases)
        out << transcript(c);
    out.close();
    return out.good() ? 0 : 2;
}
