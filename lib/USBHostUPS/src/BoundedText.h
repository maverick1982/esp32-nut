#ifndef BOUNDED_TEXT_H
#define BOUNDED_TEXT_H

#include <stddef.h>
#include <stdio.h>

/**
 * @brief Appends text to out at offset n, cutting it to fit len (terminator included).
 * n stays the length of the text in out.
 */
inline void boundedAppend(char* out, size_t len, size_t& n, const char* text) {
    if (n + 1 >= len) return;
    int w = snprintf(out + n, len - n, "%s", text);
    if (w < 0) return;
    size_t room = len - n - 1;
    n += ((size_t)w < room) ? (size_t)w : room;
}

#endif // BOUNDED_TEXT_H
