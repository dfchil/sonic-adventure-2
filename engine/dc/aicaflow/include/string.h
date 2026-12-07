/* the SDK's string.h, and the one function AICAflow takes that it lacks */
#ifndef AICAFLOW_SHINOBI_STRING_H
#define AICAFLOW_SHINOBI_STRING_H
#include_next <string.h>

void *memchr(const void *s, int c, size_t n);

#endif
