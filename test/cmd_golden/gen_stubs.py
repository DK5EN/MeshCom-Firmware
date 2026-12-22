#!/usr/bin/env python3
# /// script
# requires-python = ">=3.11"
# dependencies = ["libclang==18.1.1"]
# ///
"""Generate the logging stubs of the command golden rig (CMD-TABLE-01).

Reads the undefined symbols of the linked objects (`nm`), finds their declarations with libclang and writes one
definition per symbol: a function logs its name and arguments and returns a zero value, a variable is defined
zero-initialised and registered for the state snapshot.

    python3 test/cmd_golden/rig.py stubs

The output is committed; hand-written behaviour lives in rig_stubs.cpp and is listed there, its symbols are defined, so
they never show up here. Run it again only when the command code calls something new.
"""

from __future__ import annotations

import argparse
import subprocess
import sys
from pathlib import Path

from clang import cindex
from clang.cindex import CursorKind as K
from clang.cindex import TypeKind as T

ROOT = Path(__file__).resolve().parents[2]


def qualified(cur: cindex.Cursor) -> str:
    parts = [cur.spelling]
    p = cur.semantic_parent
    while p is not None and p.kind != K.TRANSLATION_UNIT:
        if p.spelling:
            parts.append(p.spelling)
        p = p.semantic_parent
    return "::".join(reversed(parts))


def param_decl(t: cindex.Type, name: str) -> str:
    c = t
    if c.kind == T.POINTER and c.get_pointee().get_canonical().kind == T.CONSTANTARRAY:
        a = c.get_pointee()
        return f"{a.element_type.spelling} (*{name})[{a.element_count}]"
    if c.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
        return f"{c.element_type.spelling} *{name}"
    return f"{c.spelling} {name}"


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--undef", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--source", default="src/command_functions.cpp")
    ap.add_argument("--extra", action="append", default=[], help="further source files to search for declarations")
    ap.add_argument("flags", nargs="*")
    a = ap.parse_args()
    undef = {s.strip() for s in Path(a.undef).read_text().split() if s.strip()}
    res = subprocess.run(["clang", "-print-resource-dir"], capture_output=True, text=True, check=True).stdout.strip()
    sdk = subprocess.run(["xcrun", "--show-sdk-path"], capture_output=True, text=True, check=True).stdout.strip()
    flags = [*a.flags, "-x", "c++", "-isysroot", sdk, "-isystem", f"{sdk}/usr/include/c++/v1", "-isystem", f"{res}/include"]
    # the system library matches the SDK headers; the pip package only brings the Python bindings
    libs = [Path(d) / "usr/lib/libclang.dylib" for d in ("/Library/Developer/CommandLineTools",)]
    for lib in libs:
        if lib.exists():
            cindex.Config.set_library_file(str(lib))
    found: dict[str, str] = {}
    state: dict[str, str] = {}
    headers: set[str] = set()
    for src in [a.source, *a.extra]:
        tu = cindex.Index.create().parse(str(ROOT / src), args=flags)
        fatal = [d for d in tu.diagnostics if d.severity >= 4]
        if fatal:
            print("parse problem:", src, fatal[0], file=sys.stderr)
        for cur in tu.cursor.walk_preorder():
            if cur.kind not in (K.FUNCTION_DECL, K.CXX_METHOD, K.VAR_DECL, K.CONSTRUCTOR):
                continue
            m = cur.mangled_name
            if m not in undef or m in found:
                if ("_" + m) in undef:
                    m = "_" + m
                if m not in undef or m in found:
                    continue
            src_file = Path(cur.location.file.name) if cur.location.file else None
            if src_file is None or not (ROOT in src_file.resolve().parents):
                continue   # C library
            if src_file.suffix == ".h":
                headers.add(str(src_file.resolve().relative_to(ROOT)))
            q = qualified(cur)
            if cur.kind == K.VAR_DECL:
                t = cur.type
                if t.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
                    dims, e = "", t
                    while e.kind in (T.CONSTANTARRAY, T.INCOMPLETEARRAY):
                        dims += f"[{e.element_count if e.kind == T.CONSTANTARRAY else 64}]"
                        e = e.element_type
                    found[m] = f"{e.spelling} {q}{dims};"
                else:
                    found[m] = f"{t.spelling} {q}{{}};"
                if q != "meshcom_settings":   # observed member by member
                    state[m] = q
                continue
            args = list(cur.get_arguments())
            plist = ", ".join(param_decl(p.type, f"a{i}") for i, p in enumerate(args))
            if cur.type.is_function_variadic():
                plist += ", ..."
            const = " const" if cur.kind == K.CXX_METHOD and cur.is_const_method() else ""
            log = "".join(f", a{i}" for i in range(len(args)))
            rt = cur.result_type
            if rt.get_canonical().kind in (T.ENUM, T.RECORD):
                rt = rt.get_canonical()   # a nested type needs its class name
            body = f'rigCall("{q}"{log});'
            for i, p in enumerate(args):   # output parameters: a defined value instead of what the stack held
                c = p.type.get_canonical()
                if c.kind in (T.LVALUEREFERENCE, T.POINTER) and not c.get_pointee().is_const_qualified():
                    if c.get_pointee().get_canonical().kind not in (T.VOID, T.FUNCTIONPROTO):
                        body += f" rigZero({'a%d' % i if c.kind == T.POINTER else '&a%d' % i});"
            if rt.get_canonical().kind != T.VOID:
                body += f' return rigReturn<{rt.spelling}>("{q}");'
            lang = 'extern "C" ' if not m.startswith("__Z") else ""
            found[m] = f"{lang}{rt.spelling} {q}({plist}){const} {{ {body} }}"
    missing = sorted(undef - set(found))
    out = ["// Generated by test/cmd_golden/gen_stubs.py -- do not edit by hand.", ""]
    out += [f'#include "{h.removeprefix("src/")}"' for h in sorted(headers) if h.startswith("src/")] + [""]
    out += [found[k] for k in sorted(found, key=lambda k: (k not in state, found[k]))]
    out += ["", "static void rigStateGenerated()", "{"]
    out += [f"    RIG_STATE({q});" for q in sorted(state.values())]
    out += ["}", ""]
    Path(a.out).write_text("\n".join(out))
    print(f"{len(found)} stubs, {len(state)} of them variables; without declaration: {len(missing)}")
    print("\n".join(missing))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
