/* Blood's format() passes each argument's bits in a u64 array. SysV varargs requires
 * doubles in vector registers, so format one conversion at a time with its actual type. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>

static size_t append(char *out, size_t cap, size_t at, const char *text, int n) {
    if (n < 0) return at;
    const size_t room = at + 1 < cap ? cap - at - 1 : 0;
    const size_t copy = (size_t)n < room ? (size_t)n : room;
    if (copy) memcpy(out + at, text, copy);
    if (cap) out[at + copy < cap ? at + copy : cap - 1] = 0;
    return at + (size_t)n;
}

int bb_gpu_format(char *out, size_t cap, const char *format, const uint64_t *args, size_t count) {
    size_t at = 0, argument = 0;
    if (cap) out[0] = 0;
    while (*format) {
        if (*format != '%') {
            if (at + 1 < cap) { out[at] = *format; out[at + 1] = 0; }
            ++at; ++format; continue;
        }
        if (format[1] == '%') {
            if (at + 1 < cap) { out[at] = '%'; out[at + 1] = 0; }
            ++at; format += 2; continue;
        }
        const char *begin = format++;
        char spec[64], body[56];
        size_t n = 0;
        while (*format && *format != 'a' && *format != 'A' && *format != 'e' && *format != 'E' &&
               *format != 'f' && *format != 'F' && *format != 'g' && *format != 'G' &&
               *format != 'd' && *format != 'i' && *format != 'u' && *format != 'o' &&
               *format != 'x' && *format != 'X' && *format != 'c' && *format != 's' && *format != 'p' && *format != 'n') {
            if (n + 1 >= sizeof(body)) return -1;
            body[n++] = *format++;
        }
        const char conversion = *format;
        if (!conversion || conversion == 'n' || argument >= count) return -1;
        ++format;
        body[n] = 0;
        /* Remove the original integer length modifier; every integer argument arrives in 64 bits. */
        size_t prefix = 0;
        while (prefix < n && body[prefix] != 'h' && body[prefix] != 'l' && body[prefix] != 'j' &&
               body[prefix] != 'z' && body[prefix] != 't' && body[prefix] != 'L') ++prefix;
        const int integer = conversion == 'd' || conversion == 'i' || conversion == 'u' || conversion == 'o' ||
                            conversion == 'x' || conversion == 'X';
        if (snprintf(spec, sizeof(spec), "%%%.*s%s%c", (int)prefix, body, integer ? "ll" : "", conversion) < 0) return -1;
        char text[2048];
        int made;
        if (conversion == 'a' || conversion == 'A' || conversion == 'e' || conversion == 'E' ||
            conversion == 'f' || conversion == 'F' || conversion == 'g' || conversion == 'G') {
            double value;
            memcpy(&value, &args[argument], sizeof(value));
            made = snprintf(text, sizeof(text), spec, value);
        } else if (conversion == 's') {
            made = snprintf(text, sizeof(text), spec, (const char *)(uintptr_t)args[argument]);
        } else if (conversion == 'p') {
            made = snprintf(text, sizeof(text), spec, (void *)(uintptr_t)args[argument]);
        } else if (conversion == 'c') {
            made = snprintf(text, sizeof(text), spec, (int)args[argument]);
        } else if (conversion == 'd' || conversion == 'i') {
            made = snprintf(text, sizeof(text), spec, (long long)args[argument]);
        } else {
            made = snprintf(text, sizeof(text), spec, (unsigned long long)args[argument]);
        }
        if (made < 0) return -1;
        at = append(out, cap, at, text, made);
        ++argument;
        (void)begin;
    }
    return at > 0x7fffffff ? -1 : (int)at;
}
