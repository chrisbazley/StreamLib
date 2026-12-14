/* Seek origins for StreamLib back ends, including freestanding targets. */
#ifndef StreamSeek_h
#define StreamSeek_h

#include <stdio.h>

/* Use the C library's values when they are provided. */
#ifndef SEEK_SET
#define SEEK_SET 0
#endif
#ifndef SEEK_CUR
#define SEEK_CUR 1
#endif
#ifndef SEEK_END
#define SEEK_END 2
#endif

#endif /* StreamSeek_h */
