/* The Windows side of the game's window: the system's light or dark colours, the window menu's
 * "About...", and message boxes in the same colours. */
#ifndef HOST_WIN_H
#define HOST_WIN_H
#define HOST_TITLE "Need for Speed: Porsche Unleashed"
#ifdef _WIN32
void host_theme_init(void);                      /* before the first window */
/* the game's window (an HWND), on the thread that made it. pump: called every few ms while Windows runs
 * a loop of its own on that thread (the window is dragged, its menu or the About box is open) */
void host_window(void *hwnd, void (*pump)(void));
void host_message(const char *text);             /* UTF-8; waits for OK */
void host_window_size(int *w, int *h);           /* 1280x720 at the system's scale, within the work area */
#endif
#endif
