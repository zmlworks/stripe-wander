/* Monitor brightness over DDC/CI (Dxva2).  One worker thread; the owner only says what it wants. */
#include "bright.h"
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>
#include "logic.h"

#ifndef BR_API
#define BR_API(name) name
#endif

static SRWLOCK gLock = SRWLOCK_INIT;
static HANDLE  gEv, gTh;
static HWND    gNote;
static HMONITOR gMon;
static int     gWant = -1, gQuit;            /* gWant: 0..100 = change to this, -1 = restore */

static PHYSICAL_MONITOR gPm;                 /* held while the brightness is changed */
static DWORD   gSaved;
static int     gActive;

static void note(HWND w, int n) { if (w) PostMessageW(w, WM_APP, (WPARAM)n, 0); }

/* read the current value, set the wanted one; returns 0 when the monitor does not answer */
static int change(HMONITOR mon, int pct)
{
    PHYSICAL_MONITOR a[8];
    DWORD n = 0, lo, cur, hi, to;
    if (!BR_API(GetNumberOfPhysicalMonitorsFromHMONITOR)(mon, &n) || !n) return 0;
    if (n > 8) n = 8;
    if (!BR_API(GetPhysicalMonitorsFromHMONITOR)(mon, n, a)) return 0;
    gPm = a[0];                              /* the first one only (a cloned display has several) */
    if (n > 1) BR_API(DestroyPhysicalMonitors)(n - 1, a + 1);
    if (BR_API(GetMonitorBrightness)(gPm.hPhysicalMonitor, &lo, &cur, &hi) && hi > lo) {
        to = sw_bright_map(lo, hi, pct);
        if (to == cur || BR_API(SetMonitorBrightness)(gPm.hPhysicalMonitor, to)) {
            gSaved = cur;
            return 1;
        }
    }
    BR_API(DestroyPhysicalMonitors)(1, &gPm);
    return 0;
}

static void leave(void)
{
    BR_API(SetMonitorBrightness)(gPm.hPhysicalMonitor, gSaved);
    BR_API(DestroyPhysicalMonitors)(1, &gPm);
    gActive = 0;
}

static DWORD WINAPI work(void *arg)
{
    (void)arg;
    for (;;) {
        int want, quit;
        HMONITOR mon;
        HWND w;
        WaitForSingleObject(gEv, INFINITE);
        AcquireSRWLockExclusive(&gLock);
        want = gWant; quit = gQuit; mon = gMon; w = gNote;
        ReleaseSRWLockExclusive(&gLock);
        if (want >= 0 && !gActive) {
            gActive = change(mon, want);
            note(w, gActive ? BRIGHT_CHANGED : BRIGHT_NONE);
        } else if (want < 0 && gActive) {
            leave();
            note(w, BRIGHT_RESTORED);
        }
        if (quit) return 0;
    }
}

static void post(int want, int quit)
{
    AcquireSRWLockExclusive(&gLock);
    gWant = want; gQuit |= quit;
    ReleaseSRWLockExclusive(&gLock);
    SetEvent(gEv);
}

void bright_enter(HWND hwnd, HMONITOR mon, int pct)
{
    if (!gTh) {
        gEv = CreateEventW(NULL, FALSE, FALSE, NULL);
        gTh = CreateThread(NULL, 0, work, NULL, 0, NULL);
        if (!gTh) return;
    }
    AcquireSRWLockExclusive(&gLock);
    gNote = hwnd; gMon = mon;
    ReleaseSRWLockExclusive(&gLock);
    post(pct, 0);
}

void bright_leave(void)
{
    if (gTh) post(-1, 0);
}

void bright_end(void)
{
    if (!gTh) return;
    AcquireSRWLockExclusive(&gLock);
    gNote = NULL;
    ReleaseSRWLockExclusive(&gLock);
    post(-1, 1);
    WaitForSingleObject(gTh, 3000);
}
