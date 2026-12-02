/* access to Musashi's internal STOP state (for comparison with translated code). */
#include "m68kcpu.h"
int  ngl_mus_stopped(void) { return CPU_STOPPED != 0; }
void ngl_mus_set_stopped(int s) { if (s) CPU_STOPPED |= STOP_LEVEL_STOP; else CPU_STOPPED &= ~STOP_LEVEL_STOP; }
