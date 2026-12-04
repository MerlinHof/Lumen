#ifndef LUMEN_PREFERENCES_H
#define LUMEN_PREFERENCES_H
#include "../../tools/sdk/lumen_reader_styles.h"
/* Value snapshots: apps never retain pointers into the settings UI. */
typedef struct {
    int size, leading, margin, font, alignment, letterspace, paragraph, indent, book_default;
} ReaderPreferences;
ReaderPreferences preferences_reader(void);
int preferences_keyboard_language(void);
#endif
