/* (port: the Next build's switchable code banks, src/far_call.asm: in a file whose code is in
 * one, this, included first, renames the functions it defines - its own calls to them call them
 * directly, everyone else's go through the stubs, made by tools/far_stubs.py with the names.
 * Nothing in the host build or the Z80 check.) */
#if defined(__Z88DK_ZXNEXT__) && defined(FAR_BANKED)
#include "far_names.h"
#endif
