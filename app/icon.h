#ifndef ICON_H
#define ICON_H
/* Makes <to>: a copy of the XMB's own icon file <from> with the cup in place of three pictures
 * this XMB does not use (the item "Account Management": FW, GA, GE). Nothing of Sony's leaves the
 * player's memory stick. Returns 1 when <to> is new, 0 when it was there already, < 0 on trouble. */
int icon_build(const char* from, const char* to);
#endif
