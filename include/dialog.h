#ifndef DIALOG_H
#define DIALOG_H

#include <stdint.h>

// Dialog box (DESIGN-ARPG.md, "Diálogo con texto"): one line of at most DIALOG_MAX_CHARS characters with the name of who
// speaks. The text appears letter by letter (~30 letters/s) with a funeral pip every three letters (none on spaces); A with the line
// half shown completes it, with the whole line shown goes on to the next one, and after the last one the box closes.
// While dialog_active() the combat is frozen: main.c stops the simulation (enemies, hero, projectiles) and draws the box on the
// touch screen. Any character can use it; the owner polls dialog_active() to know when its scene is over.

#define DIALOG_MAX_CHARS 46        // longest line, in characters (UTF-8 letters count once)
#define DIALOG_LETTER_FRAMES 2     // frames per letter: 60 / 2 = 30 letters per second
#define DIALOG_PIP_EVERY 3         // one pip every this many letters (spaces do not count)
#define DIALOG_INPUT_GRACE 12      // frames at the start of the box during which A is ignored (a press that was already going on)

// Opens the box. `name` and `lines` must stay valid while it is open (string literals). Ignored when n < 1.
void dialog_start(const char *name, const char *const *lines, int n);
int dialog_active(void);
// Once per frame while the box is open and the game is not paused. a_pressed: A went down this frame.
void dialog_update(int a_pressed);
// Closes the box at once (room change, death).
void dialog_cancel(void);

const char *dialog_name(void);
// The part of the current line shown so far (valid until the next dialog_update).
const char *dialog_text(void);
// 1 when the whole line is on screen (the box then shows that A goes on).
int dialog_line_done(void);

#endif
