#include <3ds.h>

struct UIScreen;
void draw_gamepad_keyboard(struct UIScreen *keyboard);

SwkbdButton read_text(char *text, char *title, int limit);