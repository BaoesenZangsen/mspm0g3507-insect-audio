#ifndef DISPLAY_H
#define DISPLAY_H

#include <stdbool.h>
#include <stdint.h>

void Display_clear(void);
void Display_text(unsigned column, unsigned page, const char *text);
void Display_rect(unsigned x, unsigned y, unsigned width, unsigned height, bool on);
void Display_presentPage(unsigned page);

#endif
