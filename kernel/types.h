#ifndef XURA_TYPES_H
#define XURA_TYPES_H

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

_Static_assert(sizeof(void *) == 8, "XuraOS requires a 64-bit kernel");

#endif
