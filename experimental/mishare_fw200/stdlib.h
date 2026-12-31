#ifndef A7C_MIN_STDLIB_H
#define A7C_MIN_STDLIB_H
#include <stddef.h>
void *malloc(size_t n);
void free(void *p);
void *calloc(size_t n, size_t size);
void abort(void);
#endif
