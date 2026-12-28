/* pocket-hold: a black window that is there as long as engine/run is, behind
 * the app's and the games'.  In Game Mode Steam ends a program that has no
 * window left, and between the app's window and a game's there is none for a
 * moment: each is a process of its own.  Says "up" once its window is.
 *
 * SPDX-License-Identifier: MIT */
#include <SDL3/SDL.h>
#include <signal.h>
#include <stdio.h>
#include <sys/prctl.h>
#include <unistd.h>

int main(void) {
    pid_t parent = getppid();
    prctl(PR_SET_PDEATHSIG, SIGTERM);
    prctl(PR_SET_NAME, "pocket-hold");
    if (getppid() != parent) return 0;
    /* a signal just ends it */
    SDL_SetHint(SDL_HINT_NO_SIGNAL_HANDLERS, "1");
    SDL_SetHint(SDL_HINT_VIDEO_MINIMIZE_ON_FOCUS_LOSS, "0");
    SDL_SetAppMetadata("Pocket Armada", NULL, "pocket-armada");
    if (!SDL_Init(SDL_INIT_VIDEO)) { fprintf(stderr, "pocket-hold: %s\n", SDL_GetError()); return 1; }
    SDL_Rect area = {0, 0, 1280, 720};
    SDL_GetDisplayBounds(SDL_GetPrimaryDisplay(), &area);
    SDL_Window *window = SDL_CreateWindow("Pocket Armada", area.w, area.h, SDL_WINDOW_FULLSCREEN);
    if (!window) { fprintf(stderr, "pocket-hold: %s\n", SDL_GetError()); return 1; }
    SDL_HideCursor();
    SDL_SyncWindow(window);
    /* drawn once, and only again when the display lost it: gamescope shows the
     * window drawn last */
    for (int up = 0;;) {
        SDL_Surface *surface = SDL_GetWindowSurface(window);
        if (surface) { SDL_FillSurfaceRect(surface, NULL, 0xFF000000u); SDL_UpdateWindowSurface(window); }
        if (!up++) { puts("up"); fclose(stdout); }
        for (SDL_Event event;;) {
            if (!SDL_WaitEvent(&event)) { sleep(1); continue; }
            /* closed by the desktop: all of it is meant */
            if (event.type == SDL_EVENT_QUIT || event.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) { kill(parent, SIGTERM); return 0; }
            if (event.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) break;
        }
    }
}
