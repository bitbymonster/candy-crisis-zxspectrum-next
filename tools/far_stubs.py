#!/usr/bin/env python3
"""The game's switchable code banks (src/far_call.asm, src/game/far.h; the Next build only):
for each C file whose code is in a bank mapped at 0xc000 only while it runs, the functions it
defines (not static) are reached through stubs in main memory, which map the bank, call the
function and map back what was there.

Writes far_names.h (for each such file, under FAR_<file>: #define F F_far for each of its
functions, so that the file's own definitions and calls get the new name, while every other
file calls F, the stub) and far_stubs.asm (each F: the bank's first page into A, F_far into HL,
jump to far_call).

Usage: far_stubs.py OUTDIR PAGE:FILE.c ..."""
import os
import re
import sys

# a definition: a type and a name at the start of a line, its parameters, then "{" (on the line
# or the next), not "static"
DEF = re.compile(r"^(?!static\b)(?:[A-Za-z_][\w \t\*]*?[\s\*])([A-Za-z_]\w*)\s*\([^;{]*\)\s*(?:\{|$)", re.M)


def functions(path):
    src = open(path).read()
    src = re.sub(r"/\*.*?\*/", "", src, flags=re.S)
    src = re.sub(r"//[^\n]*", "", src)
    src = re.sub(r"^#if 0\b.*?^#endif", "", src, flags=re.S | re.M)
    out = []
    for m in DEF.finditer(src):
        rest = src[m.end():m.end() + 200].lstrip()
        if m.group(0).rstrip().endswith("{") or rest.startswith("{"):
            if m.group(1) not in out:
                out.append(m.group(1))
    return out


def main():
    outdir = sys.argv[1]
    names, stubs = [], []
    for arg in sys.argv[2:]:
        page, path = arg.split(":", 1)
        base = os.path.splitext(os.path.basename(path))[0]
        fns = functions(path)
        names.append(f"#ifdef FAR_{base}\n" + "".join(f"#define {f} {f}_far\n" for f in fns) + "#endif\n")
        for f in fns:
            stubs.append(f"        PUBLIC  _{f}\n        EXTERN  _{f}_far\n_{f}:\n        ld      a, {page}\n"
                         f"        ld      hl, _{f}_far\n        jp      far_call\n")
    open(os.path.join(outdir, "far_names.h"), "w").write(
        "/* Made by tools/far_stubs.py: the switchable banks' functions, renamed in their own files */\n"
        + "".join(names))
    open(os.path.join(outdir, "far_stubs.asm"), "w").write(
        "; Made by tools/far_stubs.py: a stub for each function in a switchable bank (src/far_call.asm)\n\n"
        "        SECTION code_user\n        EXTERN  far_call\n\n" + "\n".join(stubs))


if __name__ == "__main__":
    main()
