#ifndef BRIGHT_H
#define BRIGHT_H
#include <windows.h>

/* Monitor brightness over DDC/CI, only while the stripes are full screen.  The calls take 50-300 ms, so they
 * run on one worker thread; the callers never wait (except bright_end).  note is posted to hwnd as WM_APP,
 * wParam = BRIGHT_*. */
enum { BRIGHT_CHANGED = 1, BRIGHT_RESTORED, BRIGHT_NONE };

void bright_enter(HWND note, HMONITOR mon, int pct);   /* read the current value, set pct % */
void bright_leave(void);                               /* put the value back (does nothing when not changed) */
void bright_end(void);                                 /* restore and stop the worker; waits up to 3 s */

#endif
