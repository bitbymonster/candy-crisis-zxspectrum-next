/* The port's game logic (src/game) run as the reference is (tools/reference/build.py): a
 * CPU-vs-CPU game at CC_TRACE_LEVEL, traced every tick (trace.c), for tools/logic_check.sh. */
#include "trace.h"
#include "game.h"
#include "gameticks.h"
#include "tutorial.h"

/* (the keys: none, or the monkey's; the original's CheckKeys reads the keyboard) */
void CheckKeys(void)
{
    if (trace_monkey())
        trace_keys();
}

int main(void)
{
    trace_open();
    if (!g_trace)
        return 1;
    g_port_seed = trace_seed();
    GameInit();
    if (trace_tutorial()) { /* (as main.c starts it, the original's level.c) */
        InitGame(kAutoControl, kNobodyControl);
        level = kTutorialLevel;
        BeginRound(true);
        InitTutorial();
    } else {
        InitGame(trace_monkey() ? kPlayerControl : kAIControl, trace_solo() ? kNobodyControl : kAIControl);
        level = trace_level();
        BeginRound(true);
    }
    showStartMenu = false; /* (as the reference's start: trace_tick ends the run when it is set) */
    for (;;) {
        GameTick();
        trace_tick(); /* (ends the run at the end) */
        g_ticks++;
    }
}
