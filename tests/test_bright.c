/* The brightness worker against a fake monitor (Windows build, run under Wine or on Windows):
 *   enter reads the value then writes the wanted one; leave writes the saved one; nothing is written twice;
 *   a monitor that does not answer is left alone; bright_end restores before it returns. */
#include <stdio.h>
#include <windows.h>
#include <physicalmonitorenumerationapi.h>
#include <highlevelmonitorconfigurationapi.h>

/* the fake monitor */
static int fake_ok = 1, fake_reads, fake_writes, fake_made, fake_destroyed;
static DWORD fake_lo = 20, fake_hi = 80, fake_cur = 65, fake_last_write;
static BOOL f_count(HMONITOR m, LPDWORD n) { (void)m; if (!fake_ok) return FALSE; *n = 1; return TRUE; }
static BOOL f_get(HMONITOR m, DWORD n, PHYSICAL_MONITOR *a) { (void)m; (void)n; a[0].hPhysicalMonitor = (HANDLE)1; fake_made++; return TRUE; }
static BOOL f_read(HANDLE h, LPDWORD lo, LPDWORD cur, LPDWORD hi) { (void)h; fake_reads++; *lo = fake_lo; *cur = fake_cur; *hi = fake_hi; return TRUE; }
static BOOL f_write(HANDLE h, DWORD v) { (void)h; fake_writes++; fake_last_write = v; fake_cur = v; return TRUE; }
static BOOL f_free(DWORD n, PHYSICAL_MONITOR *a) { (void)a; fake_destroyed += (int)n; return TRUE; }

#define BR_API(name) f_##name
#define f_GetNumberOfPhysicalMonitorsFromHMONITOR f_count
#define f_GetPhysicalMonitorsFromHMONITOR f_get
#define f_GetMonitorBrightness f_read
#define f_SetMonitorBrightness f_write
#define f_DestroyPhysicalMonitors f_free
#include "../src/bright.c"

static int n, fails;
#define OK(c) do { n++; if (!(c)) { fails++; printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

/* wait until the worker went quiet (the notes arrive on this thread's queue) */
static int note_wait(void)
{
    MSG m;
    DWORD t = GetTickCount();
    while (GetTickCount() - t < 2000) {
        if (PeekMessageW(&m, NULL, WM_APP, WM_APP, PM_REMOVE)) return (int)m.wParam;
        Sleep(5);
    }
    return 0;
}

int main(void)
{
    HWND w = CreateWindowExW(0, L"STATIC", L"t", 0, 0, 0, 1, 1, HWND_MESSAGE, NULL, NULL, NULL);
    OK(w != NULL);
    bright_leave();                                   /* before any worker: nothing happens */
    OK(fake_writes == 0);

    bright_enter(w, (HMONITOR)1, 50);                 /* 20..80, 50 % -> 50 */
    OK(note_wait() == BRIGHT_CHANGED);
    OK(fake_reads == 1 && fake_writes == 1 && fake_last_write == 50 && fake_made == 1);
    bright_enter(w, (HMONITOR)1, 50);                 /* already changed: no second write, no second read */
    Sleep(100);
    OK(fake_reads == 1 && fake_writes == 1);
    bright_leave();
    OK(note_wait() == BRIGHT_RESTORED);
    OK(fake_writes == 2 && fake_last_write == 65 && fake_destroyed == 1);
    bright_leave();                                   /* leaving twice writes nothing */
    Sleep(100);
    OK(fake_writes == 2);

    bright_enter(w, (HMONITOR)1, 0);                  /* 0 % -> the monitor's minimum */
    OK(note_wait() == BRIGHT_CHANGED && fake_last_write == 20);
    bright_leave();
    OK(note_wait() == BRIGHT_RESTORED && fake_cur == 65);

    fake_cur = 20;                                    /* already at the wanted value: no write for the change */
    bright_enter(w, (HMONITOR)1, 0);
    OK(note_wait() == BRIGHT_CHANGED && fake_writes == 4);
    bright_leave();
    OK(note_wait() == BRIGHT_RESTORED);
    fake_cur = 65;

    fake_ok = 0;                                      /* no DDC/CI: silent, nothing written */
    {
        int before = fake_writes;
        bright_enter(w, (HMONITOR)1, 10);
        OK(note_wait() == BRIGHT_NONE);
        bright_leave();
        Sleep(100);
        OK(fake_writes == before);
    }
    fake_ok = 1;

    bright_enter(w, (HMONITOR)1, 100);                /* the program ends while changed: end restores, waiting */
    OK(note_wait() == BRIGHT_CHANGED && fake_cur == 80);
    bright_end();
    OK(fake_cur == 65);
    bright_end();                                     /* a second call returns at once */

    printf("%d checks, %d failed\n", n, fails);
    return fails != 0;
}
