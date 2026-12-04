/* Input mapping: for each player one keyboard key and one gamepad button per Neo Geo input, plus button
 * combinations (A+B, C+D, B+C, A+B+C) that press several Neo Geo buttons with one key or button.
 * Player 1 uses the first connected gamepad, player 2 the second; both can also share the keyboard.
 * The left stick always moves as well. Stored in launcher.ini (settings.h), edited on the CONTROLS pages
 * of the library and the in-game menu (controls_ui.cpp), read every frame by the main loop (main.c). */
#pragma once

#ifdef __cplusplus
extern "C" {
#endif

/* the combinations come last, so settings files written before them stay valid */
enum { NGI_UP, NGI_DOWN, NGI_LEFT, NGI_RIGHT, NGI_A, NGI_B, NGI_C, NGI_D, NGI_START, NGI_SELECT,
       NGI_AB, NGI_CD, NGI_BC, NGI_ABC, NGI_COIN, NGI_COUNT };   /* COIN: arcade mode */

/* gamepad bindings: an SDL_GameControllerButton, or one of these for the analog triggers */
enum { NGI_PAD_NONE = -1, NGI_PAD_LT = 100, NGI_PAD_RT = 101 };

typedef struct {
    int key[2][NGI_COUNT];       /* SDL_Scancode, 0 = none */
    int pad[2][NGI_COUNT];       /* see above */
} NglInputMap;

void ngl_input_defaults(NglInputMap *m);

#ifdef __cplusplus
}
#endif
