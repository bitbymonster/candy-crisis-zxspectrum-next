#!/usr/bin/env python3
"""Build the original game (a Candy Crisis checkout's src/, copied, never changed in place) as
the reference for the port: the same game, with hooks for tracing it tick by tick
(tools/reference/trace.c):

  * the tick counter (MTickCount) is a count of passes of the main loop while tracing, so one
    pass is one tick (it is about that anyway, at 60 frames a second), and runs repeat exactly;
  * both players' piece seeds are fixed (CC_TRACE_SEED);
  * the title and the menu are skipped: a game with the computer playing both sides starts at
    once, at CC_TRACE_LEVEL (as the pause menu's "warp" with option held makes one); with
    CC_TRACE_SOLO, nobody on the right (solitaire); with CC_TRACE_TUTORIAL, the tutorial (its
    end's fade left out: it waits for the clock);
  * the resources are read from CC_RES;
  * after each pass, trace_tick() writes the state.

Every change is a text replacement that must match exactly once, or the build stops.

Usage: build.py CHECKOUT OUTDIR   (makes OUTDIR/candycrisis_ref; run tools/reference/run.sh)"""
import glob
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))

EDITS = {
    "gameticks.c": [
        ("MTicks MTickCount()\n{\n",
         "extern int g_trace;\nextern unsigned int g_trace_ticks;\n\n"
         "MTicks MTickCount()\n{\n\tif (g_trace) return g_trace_ticks;\n"),
    ],
    "random.c": [
        ("randomSeed[0] = randomSeed[1] = (unsigned int) SDL_GetTicks();",
         "randomSeed[0] = randomSeed[1] = g_trace ? trace_seed() : (unsigned int) SDL_GetTicks();"),
        ('#include "random.h"\n',
         '#include "random.h"\n\nextern int g_trace;\nunsigned int trace_seed( void );\n'),
        ("void InitRandom( int inNumPieces )",
         "unsigned int TraceRandomSeed( void ) { return internalRandomSeed; }\n\n"
         "void InitRandom( int inNumPieces )"),
    ],
    "tutorial.c": [  # (its fade waits for the clock, which a trace moves only between ticks)
        ("void EndTutorial( void )\n{\n",
         "extern int g_trace;\n\nvoid EndTutorial( void )\n{\n\tif (g_trace) { showStartMenu = true; return; }\n"),
    ],
    "keyselect.c": [
        ("void CheckKeys()\n{\n",
         "extern int g_trace;\nint trace_monkey( void );\nvoid trace_keys( void );\n\n"
         "void CheckKeys()\n{\n\tif (g_trace) {\n\t\tif (trace_monkey( )) trace_keys( );\n\t\treturn;\n\t}\n"),
    ],
    "main.c": [
        ("void Initialize(void)\n{\n",
         "void Initialize(void)\n{\n\tif (SDL_getenv(\"CC_RES\")) {\n"
         "\t\tSDL_snprintf(candyCrisisResources, sizeof(candyCrisisResources), \"%s/\", SDL_getenv(\"CC_RES\"));\n"
         "\t\tgoto dataPathFound;\n\t}\n"),
        ("\tSDL_free(basePath);\n#endif\n",
         "\tSDL_free(basePath);\n#endif\ndataPathFound:\n"),
        ("\tLoadPrefs( );\n\tReserveMonitor( );\n\tShowTitle( );\n",
         "\tLoadPrefs( );\n\tReserveMonitor( );\n\ttrace_open( );\n"
         "\tif (g_trace && trace_tutorial( )) {\n\t\tRetrieveResources( );\n\t\tInitGame( kAutoControl, kNobodyControl );\n\t\tlevel = kTutorialLevel;\n"
         "\t\tBeginRound( true );\n\t\tInitTutorial( );\n\t\tshowStartMenu = false;\n\t} else\n"
         "\tif (g_trace) {\n\t\tRetrieveResources( );\n\t\tInitGame( trace_monkey( )? kPlayerControl: kAIControl, trace_solo( )? kNobodyControl: kAIControl );\n\t\tlevel = trace_level( );\n"
         "\t\tBeginRound( true );\n\t\tshowStartMenu = false;\n\t} else\n\tShowTitle( );\n"),
        ("        UpdateSound( );\n        DoFullRepaint = NoPaint;\n",
         "        UpdateSound( );\n        if (g_trace) trace_tick( );\n        DoFullRepaint = NoPaint;\n"),
        ('#include "main.h"\n',
         '#include "main.h"\n\nextern int g_trace;\nvoid trace_open( void );\n'
         'int trace_level( void );\nvoid trace_tick( void );\nint trace_monkey( void );\nint trace_solo( void );\n'
         'int trace_tutorial( void );\nvoid InitTutorial( void );\n'),
    ],
}


def main():
    checkout, out = sys.argv[1], os.path.abspath(sys.argv[2])
    src = os.path.join(out, "src")
    if os.path.exists(src):
        shutil.rmtree(src)
    shutil.copytree(os.path.join(checkout, "src"), src)
    for name, edits in EDITS.items():
        path = os.path.join(src, name)
        text = open(path).read()
        for old, new in edits:
            n = text.count(old)
            if n != 1:
                sys.exit(f"{name}: expected one match, found {n}:\n{old}")
            text = text.replace(old, new)
        open(path, "w").write(text)
    for f in ("trace.c", "trace.h"):
        shutil.copy(os.path.join(HERE, f), src)
    flags = subprocess.run(["pkg-config", "--cflags", "--libs", "sdl3"], capture_output=True,
                           text=True, check=True).stdout.split()
    sources = sorted(glob.glob(os.path.join(src, "*.c")) + glob.glob(os.path.join(src, "support", "*.c")))
    cmd = ["cc", "-O1", "-g", "-w", "-std=gnu11", "-I" + src, "-I" + os.path.join(src, "support"),
           *sources, *flags, "-o", os.path.join(out, "candycrisis_ref")]
    subprocess.run(cmd, check=True)
    print(os.path.join(out, "candycrisis_ref"))


if __name__ == "__main__":
    main()
