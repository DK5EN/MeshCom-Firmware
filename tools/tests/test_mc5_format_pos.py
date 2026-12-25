"""Injected sensor values of tools/bench/mc5_format.py (pos block): canned logs, no hardware."""

from __future__ import annotations

import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(REPO / "bench"))
sys.path.insert(0, str(REPO))

import mc5_format as F  # noqa: E402
from lora_corpus import mc5_frame  # noqa: E402

SND, R5, R4, PL = "DK5EN-1", "DK5EN-14", "DK5EN-92", "DK5EN-90"
LATLON = "5226.00N/01323.00E#"


def tx_line(i: int, text: str) -> str:
    return f"21:20 TX-LoRa  059 : x{i:08X} H04 S0 T0 M00 {SND}>*:{text} HW:43"


def rx_line(i: int, text: str) -> str:
    return f"[LOG] 059 : x{i:08X} H04 S0 T0 M00 {SND}>*:{text} HW:46 RSSI:-60 SNR:6 DUP:n OWN:- t=1"


def mc5_line(fields: dict[str, int], extra: list[tuple[int, int]], sender: str = SND) -> str:
    call, ssid = mc5_frame.call_parse(sender)
    raw = mc5_frame.encode(
        {
            "type": 1, "call": call, "ssid": ssid, "id": 0x1234, "server": 0, "track": 0, "mesh": 0,
            "offline": 0, "targeted": 0, "hop": 0, "prio": 0, "relays": [],
            "lat": 1, "lon": 1, "sym": "/#", "fields": fields, "extra": extra, "comment": b"", "name": b"",
        }
    )  # fmt: skip
    return f"[MC5];rx;id;00001234;len;{len(raw)};rssi;-60;snr;6;hex;{raw.hex()}"


VALS = {
    "temp": 21.5,
    "temp2": -3.5,
    "hum": 40.5,
    "press": 1010.2,
    "qfe": 120.0,
    "wind": 12.3,
    "shunt": -12.34,
    "ntc": -5.2,
}
TEXT = f"!{LATLON}/B=100/P=1010.2/H=40.5/T=21.5/O=-3.5/F=120"
FIELDS = {"B": 100, "P": 10102, "H": 405, "T": 215, "O": -35, "F": 120}
EXTRA = [(1, 123), (8, -1234), (9, -52)]


def logs(
    tx: str = TEXT,
    rx4: str = TEXT,
    fields: dict[str, int] | None = None,
    extra: list[tuple[int, int]] | None = None,
) -> dict:
    return {
        SND: [(10.0, tx_line(1, tx))] if tx else [],
        R4: [(10.5, rx_line(1, rx4))] if rx4 else [],
        PL: [],
        R5: [
            (
                10.6,
                mc5_line(FIELDS if fields is None else fields, EXTRA if extra is None else extra),
            )
        ],
    }


def verdicts(r: dict) -> dict[str, str]:
    return {d["name"]: d["verdict"] for d in r["detail"]}


def run(lg: dict, vals: dict[str, float] | None = None, **kw) -> dict:
    return F.eval_pos_inject(lg, SND, 5.0, 20.0, R5, VALS if vals is None else vals, **kw)


def test_self_test_still_ok() -> None:
    assert F.self_test() == 0


def test_every_value_exact_is_pass() -> None:
    r = run(logs())
    assert r["verdict"] == "PASS", r
    assert set(verdicts(r).values()) == {"PASS"}
    assert r["frames"] == {"tx": 1, "rx4": 1, "rx5": 1}


def test_mc4_tag_other_value_is_fail_per_value_only() -> None:
    r = run(logs(rx4=TEXT.replace("/T=21.5", "/T=21.6")))
    assert r["verdict"] == "FAIL"
    assert verdicts(r)["temp"] == "FAIL" and verdicts(r)["hum"] == "PASS"
    assert "rx4" in str([d for d in r["detail"] if d["name"] == "temp"])


def test_value_missing_in_a_heard_frame_is_fail() -> None:
    r = run(logs(rx4=TEXT.replace("/O=-3.5", "")))
    assert verdicts(r)["temp2"] == "FAIL" and "no O" in str(r["detail"])
    r = run(logs(extra=[(1, 123), (9, -52)]))  # shunt (8) lost in the MeshCom 5 frame
    assert verdicts(r)["shunt"] == "FAIL" and verdicts(r)["wind"] == "PASS"


def test_mc5_field_and_further_value_are_judged_in_their_units() -> None:
    assert verdicts(run(logs(fields={**FIELDS, "P": 10103})))["press"] == "FAIL"  # 0.1 hPa off
    assert verdicts(run(logs(extra=[(1, 124), (8, -1234), (9, -52)])))["wind"] == "FAIL"
    assert verdicts(run(logs(extra=[(1, 123), (8, -1235), (9, -52)])))["shunt"] == "FAIL"  # 0.01 mV
    assert (
        verdicts(run(logs(extra=[(1, 123), (8, -1234), (9, -53)])))["ntc"] == "FAIL"
    )  # 0.1 degree


def test_no_receiver_frame_is_partial_and_no_frame_at_all_is_fail() -> None:
    lg = logs()
    lg[R5] = []  # the MeshCom 5 copy was not heard
    r = run(lg)
    assert r["verdict"] == "PARTIAL"
    assert (
        verdicts(r)["wind"] == "PARTIAL"
    )  # a further value has no other place: not heard, nothing wrong
    assert verdicts(r)["temp"] == "PARTIAL"
    lg[R4] = []
    lg[SND] = []
    r = run(lg)
    assert r["verdict"] == "FAIL" and "no frame" in r["why"]


def test_zero_is_sent_and_absent_zero_is_fail() -> None:
    vals = {"temp": 0.0, "temp2": 0.0, "wind": 0.0, "ntc": 0.0, "analog": 0.0}
    text = f"!{LATLON}/B=100/T=0.0/O=0.0"
    ok = run(logs(text, text, {"B": 100, "T": 0, "O": 0}, [(1, 0), (9, 0), (10, 0)]), vals)
    assert ok["verdict"] == "PASS", ok
    lost = run(
        logs(text, text, {"B": 100, "T": 0, "O": 0}, [(1, 0), (10, 0)]), vals
    )  # ntc 0 not sent: the real-code gap
    assert verdicts(lost)["ntc"] == "FAIL"


def test_builder_phase_values() -> None:
    vals = {"vbus": 12.34, "vcurrent": -250.5, "uv": 7.5}
    text = f"!{LATLON}/B=100/U=12.34/I=-250.5/S=7.5"
    fields = {"B": 100, "U": 1234, "I": -2505, "S": 75}
    assert run(logs(text, text, fields, []), vals)["verdict"] == "PASS"
    assert (
        verdicts(run(logs(text, text.replace("/S=7.5", "/S=7.6"), fields, []), vals))["uv"]
        == "FAIL"
    )


def test_other_senders_frames_do_not_count() -> None:
    lg = logs()
    lg[R5].append((10.7, mc5_line(FIELDS, EXTRA, sender="DK5EN-90")))
    lg[R4].append(
        (10.8, rx_line(2, TEXT.replace("/T=21.5", "/T=99.9")).replace(f"{SND}>", "DK5EN-90>"))
    )
    assert run(lg)["verdict"] == "PASS"


def test_unconfirmed_injection_is_fail_without_looking_at_frames() -> None:
    r = run(logs(), confirmed_ok=False)
    assert r["verdict"] == "FAIL" and "not confirmed" in r["why"]


def test_commands_and_confirmation() -> None:
    cmds = F.inject_commands(
        {"temp": 20.5, "temp2": -3.5, "hum": 0.0, "press": 1010.2, "wind": 12.3}
    )
    assert cmds == [
        "--inject sens temp=20.5 temp2=-3.5 hum=0 press=1010.2",
        "--inject sens wind=12.3",
    ]
    vals = {"temp": 20.5, "hum": 0.0}
    reply = "[INJ];sens;temp;20.5\n[INJ];sens;hum;0\n"
    assert F.injected_ok(reply, vals) == []
    assert F.injected_ok("[INJ];sens;temp;20.5\n[INJ];sens;err;bad_value:hum=0", vals) == ["hum"]
    assert F.injected_ok("[INJ];inject;err;usage", vals) == [
        "temp",
        "hum",
    ]  # firmware without the command
    assert F.parse_posvalues("--posvalues off (classic frame)\n") == "off"
    assert F.parse_posvalues("--posvalues temp,hum (up to 40 of 100 bytes)") == "temp,hum"
    assert F.parse_posvalues("nothing") is None


def test_sets_are_in_the_documented_ranges_and_differ_per_sender() -> None:
    seen = []
    for k in range(4):
        sets = F.inject_sets(k)
        assert set(sets) == set(F.PHASES) == set(F.PHASE_POSVALUES)
        for vals in sets.values():
            assert all(n in F.SENS_BY_NAME for n in vals)
        c = sets["classic"]
        assert abs(c["shunt"]) <= 81.92 and 300 <= c["press"] <= 1100 and 850 <= c["qnh"] <= 1100
        assert 0 <= c["hum"] <= 100 and -55 <= c["temp"] <= 125 and c["gas"] <= 9999.9
        assert 0 <= sets["builder"]["uv"] <= 15 and 0 <= sets["builder"]["vbus"] <= 36
        assert abs(sets["builder"]["vcurrent"]) <= 3200
        assert all(v == 0 for v in sets["zero"].values())
        seen.append(c["temp"])
    assert len(set(seen)) == 4
    # every sensor the instrument knows is in a set, MeshCom 4 and MeshCom 5
    used = {n for k in range(4) for s in F.inject_sets(k).values() for n in s}
    assert used == set(F.SENS_BY_NAME)


def test_analyse_event_rows(tmp_path: Path) -> None:
    ev = {
        "idx": 0, "block": "pos", "kind": "pos", "case": "c", "sender": SND, "phase": "classic",
        "inject": VALS, "r5": R5, "confirmed": True, "t0": 5.0, "t1": 20.0,
    }  # fmt: skip
    row = F.analyse_event(tmp_path, ev, logs())[0]
    assert (row["mode"], row["verdict"]) == ("classic", "PASS")
    ev["confirmed"] = False
    assert F.analyse_event(tmp_path, ev, logs())[0]["verdict"] == "FAIL"
    old = {
        "idx": 1,
        "block": "pos",
        "kind": "pos",
        "case": "c",
        "sender": SND,
        "t0": 5.0,
        "t1": 20.0,
    }
    assert (
        F.analyse_event(tmp_path, old, {R5: [(6.0, f"[MC5];rx;more;{SND};1=125")]})[0]["mode"]
        == "more"
    )


def test_run_pos_sends_known_values_and_switches_off(monkeypatch, tmp_path: Path) -> None:
    import argparse
    import re
    import types

    sent: list[tuple[str, str]] = []
    drop = {"hum"}  # a node that never confirms this value

    def fake_ask(cap, cmd: str, wait: float = 4.0) -> str:
        sent.append((cap.name, cmd))
        out = ""
        for n, v in re.findall(r"(\w+)=(\S+)", cmd) if cmd.startswith("--inject sens ") else []:
            out += (
                f"[INJ];sens;{n};{v}\n" if n not in drop else f"[INJ];sens;err;bad_value:{n}={v}\n"
            )
        return out

    monkeypatch.setattr(F, "ask", fake_ask)
    monkeypatch.setattr(F.time, "sleep", lambda s: None)
    monkeypatch.setattr(F, "fetch", lambda url, timeout=20.0: "")
    caps = {c: types.SimpleNamespace(name=c) for c in F.OWN}
    cx = F.Ctx(
        argparse.Namespace(spacing=0.0, label="t", sync=56),
        caps,
        dict.fromkeys(F.OWN, "h"),
        tmp_path,
        [],
    )
    monkeypatch.setattr(F.Ctx, "configure", lambda self, listen5, relay=None: True)
    F.run_pos(cx)
    mine = [c for n, c in sent if n == SND]
    assert mine[0] == "--posvalues off" and mine[1] == "--inject sens off"
    assert mine[-1] == "--inject sens off"
    # hum is refused by the node: no position goes out for a phase that injects it (classic, builder), zero goes
    evs = [e for e in cx.events if e["sender"] == SND]
    assert [(e["phase"], e["confirmed"]) for e in evs] == [
        ("classic", False),
        ("zero", True),
        ("builder", False),
    ]
    assert all(e["inject"] for e in cx.events) and evs[0]["inject"]["temp"] == 20.5
    # the sender's own values differ from the next sender's
    other = [e for e in cx.events if e["sender"] == R5 and e["phase"] == "classic"][0]
    assert other["inject"]["temp"] != evs[0]["inject"]["temp"]
    assert [c for n, c in sent if n == SND].count("--sendpos") == 1  # zero only


def test_pos_block_leaves_the_mesh_channel_and_comes_back() -> None:
    """Positions go to everybody: invented values must not reach foreign nodes."""
    assert F.node_freq("x\n...FREQ 433.1750 MHz TXPWR 2 dBm RXBOOST off") == "433.1750"
    assert F.node_freq("no such line") is None
    assert abs(float(F.POS_FREQ) - 433.175) > 0.5
    src = Path(F.__file__).read_text()
    run = src[src.index("def run(a:") :]
    assert run.index("set_freq(c, POS_FREQ)") < run.index("run_pos(cx)")
    assert run.index('"--inject sens off"', run.index("finally:")) < run.index(
        "set_freq(caps[call], mhz)"
    )
