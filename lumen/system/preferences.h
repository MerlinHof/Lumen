#ifndef LUMEN_PREFERENCES_H
#define LUMEN_PREFERENCES_H
/* Serialized values 0–24 remain explicit pixel values. */
#define READER_PARAGRAPH_AUTO 25
/* Value snapshots: apps never retain pointers into the settings UI. */
typedef struct {
    int size, leading, margin, font, alignment, letterspace, paragraph, indent;
} ReaderPreferences;
ReaderPreferences preferences_reader(void);
int preferences_keyboard_language(void);
#endif
