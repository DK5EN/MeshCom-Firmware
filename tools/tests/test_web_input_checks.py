"""Web server input handling, run on the host against the code extracted from the sources:
the groups answer (CMD-04), the four address fields (CMD-06) and the import error page (WEB-01).
The console command behind the address fields is a stub that stores what it gets."""

import os
import shutil
import subprocess
from pathlib import Path

import pytest

HERE = Path(__file__).resolve().parents[2]
ROOT = Path(os.environ.get("MC_TEST_ROOT", HERE))
CXX = shutil.which("c++") or shutil.which("clang++") or shutil.which("g++")

pytestmark = pytest.mark.skipif(
    CXX is None, reason="NO C++ COMPILER: the web input tests did NOT run"
)


def _cut(rel: str, start: str, end: str, keep_end: bool = False, first: bool = False) -> str:
    text = (ROOT / rel).read_text(encoding="utf-8")
    assert first or text.count(start) == 1, (rel, start)
    a = text.index(start)
    b = text.index(end, a)
    return text[a : b + (len(end) if keep_end else 0)]


def _run(tmp: Path, source: str, shim: str = "support") -> str:
    """shim: which test/.../Arduino.h carries the String members the extracted code needs."""
    (tmp / "t.cpp").write_text(source, encoding="utf-8")
    inc = [HERE / "test" / shim, ROOT / "src", ROOT / "src" / "web_functions", HERE / "src"]
    cmd = (
        [CXX, "-std=c++17", "-DNATIVE_BUILD", "-o", str(tmp / "t")]
        + [f"-I{d}" for d in inc]
        + [str(tmp / "t.cpp")]
    )
    built = subprocess.run(cmd, capture_output=True, text=True)
    assert built.returncode == 0, built.stderr[-3000:]
    return subprocess.run([str(tmp / "t")], capture_output=True, text=True, check=True).stdout


def _setparam_source() -> str:
    setup = "src/web_functions/web_setup.cpp"
    header = "src/web_functions/web_setup.h"
    codes = "\n".join(
        line
        for line in (ROOT / header).read_text(encoding="utf-8").splitlines()
        if line.startswith("#define WS_RETURNCODE")
    )
    fields = ("setownip", "setowngw", "setownms", "setowndns")
    members = ", ".join(f"node_{f[3:]}[40]" for f in fields)
    return "\n".join(
        [
            "#include <Arduino.h>",
            "#include <cmath>",
            '#include "web_int_clamp.h"',
            '#include "ipv4_check.h"',
            "#define DBG_GEN 0",
            "#define mlog(...) ((void)0)",
            codes,
            _cut(header, "struct setupStruct {", "};", True),
            f"struct {{ char {members}; int node_gcb[6]; }} meshcom_settings;",
            "static int isPhoneReady = 0;",
            "static int sent = 0;",
            "struct CmdCtx { char *msg; bool ble, wantInfo, handled; };",
            "enum CmdEnd { CMD_TAIL };",
            "static void save_settings() {}",
            _cut("src/commands/cmd_mesh.cpp", "static CmdEnd cmdSetgrc", "\n}\n", True),
            'static void cmdRefusalClear() {}',
            'static const char *cmdRefusalText() { return ""; }',
            "static void commandAction(char *m, bool) {",
            "  ++sent;",
            # as cmdOwnAddrSet(): the real check refuses; as the matcher: a command without its argument is unknown
            '  if(!strncmp(m, "--setown", 8)) {',
            "    char *arg = strchr(m, ' ');",
            '    bool mask = !strncmp(m, "--setownms", 10);',
            "    if(!arg || !arg[1] || !(mask ? ipv4MaskOk(arg + 1) : ipv4SettingOk(arg + 1))) return;",
            "  }",
            '  if(!strncmp(m, "--setgrc ", 9)) { CmdCtx c{m, false, false, false}; cmdSetgrc(c); return; }',
            "  struct { const char *cmd; char *dst; } rows[] = {",
            *[f'    {{"--{f} ", meshcom_settings.node_{f[3:]}}},' for f in fields],
            "  };",
            '  for(auto &r : rows) if(!strncmp(m, r.cmd, strlen(r.cmd))) snprintf(r.dst, 40, "%s", m + strlen(r.cmd));',
            "}",
            _cut(setup, "enum WsParamType", "#define WSP_STR_RO"),
            "static constexpr WsParam wsParams[] = {",
            *[f'  WSP_STR("{f}", "{f}", meshcom_settings.node_{f[3:]}),' for f in fields],
            "};",
            # the host String has no String(float); no FLOAT row is in the table below
            _cut(setup, "static const WsParam *wsFindParam", "\n\n/**").replace(
                "String((float)wsNum(p.var)) :", "String((int)wsNum(p.var)) :"
            ),
            _cut(setup, "void webSetup_setParam(setupStruct *setupData){", "// MCFW-WX1: WX call"),
            _cut(
                setup, 'if(setupData->paramName.equals("setgrc")) {', "    } else", first=True
            ),  # setParam comes before getParam
            "    }",
            "}",
            "static void ask(const char *name, const char *value) {",
            "  setupStruct d; d.paramName = name; d.paramValue = value; sent = 0;",
            "  webSetup_setParam(&d);",
            '  printf("%d|%d|%s|%s\\n", (int)(d.returnCode == WS_RETURNCODE_OKAY), sent,',
            "         d.returnValue.c_str(), d.why.c_str());",
            "}",
        ]
    )


def _ask(tmp_path: Path, calls: list) -> list:
    body = "".join(f'  ask("{n}", "{v}");\n' for n, v in calls)
    out = _run(tmp_path, _setparam_source() + "\nint main() {\n" + body + "}\n")
    return [line.split("|", 3) for line in out.splitlines()]


def test_groups_answer_compares_numbers(tmp_path: Path) -> None:
    values = ("9;20;0;0;0;0", "9;20;0;0;0;0;", "9;;;;;", "9", "007; 20 ;;;;")
    good = _ask(tmp_path, [("setgrc", v) for v in values])
    assert [r[0] for r in good] == ["1"] * 5, good
    assert good[0][2] == "9;20;0;0;0;0;"


def test_groups_answer_names_the_wrong_group(tmp_path: Path) -> None:
    values = ("9;abc;0;0;0;0", "9;20;100000;0;0;0", "12x;0;0;0;0;0", "0;0;0;0;0;-5")
    bad = _ask(tmp_path, [("setgrc", v) for v in values])
    assert [r[0] for r in bad] == ["0"] * 4, bad
    assert [r[3].split()[:2] for r in bad] == [["group", n] for n in "2316"]
    assert "stored as 12;" in bad[2][3]


@pytest.mark.parametrize("name", ["setownip", "setowngw", "setownms", "setowndns"])
def test_bad_address_reaches_the_command_and_is_reported(tmp_path: Path, name: str) -> None:
    # sent: only the command can cancel the restart that the fields before this one have armed
    good = "255.255.255.0" if name == "setownms" else "192.168.1.5"
    rows = _ask(tmp_path, [(name, good), (name, "192.168.1.500")])
    ok, sent, value, why = rows[1]
    assert (ok, sent, value) == ("0", "1", good)
    assert why


def test_good_and_clearing_addresses_are_stored(tmp_path: Path) -> None:
    calls = [
        ("setownip", " 192.168.1.5 "),
        ("setownip", "none"),
        ("setownms", "255.255.255.0"),
        ("setowndns", "9.9.9.9"),
        ("setowndns", ""),
    ]
    rows = _ask(tmp_path, calls)
    assert [r[0] for r in rows] == ["1"] * 5, rows
    assert rows[4][2] == "none"
    assert rows[0][2] == "192.168.1.5"


def test_import_error_page_escapes_the_reason(tmp_path: Path) -> None:
    page = "src/web_functions/web_functions.cpp"
    source = "\n".join(
        [
            "#include <Arduino.h>",
            "#define RESPONSE_TYPE_TEXT 0",
            "static void send_http_header(int, int) {}",
            "static void web_cfg_free() {}",
            "static char web_cfg_buf[1];",
            "static int configImportJson(const char *, size_t, char *err, size_t cap)",
            '{ snprintf(err, cap, "<b>&"); return -1; }',
            "struct { template <class... A> void printf(const char *f, A... a) { ::printf(f, a...); } } web_client;",
            _cut(page, "String htmlEscape(const String &input)", "\n}\n", True),
            "static void page() {",
            "  const int n = 0; char err[320] = {0};",
            _cut(
                "src/web_functions/web_config.cpp",
                "int rc = configImportJson(",
                "// Production lock:",
            ),
            "}",
            "int main() { page(); }",
        ]
    )
    assert (
        _run(tmp_path, source, "test_web_diff/stubs")
        == "<p>config import failed: &lt;b&gt;&amp;</p>"
    )
