#ifndef S3M_LOAD_H
#define S3M_LOAD_H

#include <stdint.h>

/* Load an S3M into song (s3m.h) and far memory: 0 if it worked, else what went wrong. */
const char *s3m_load(const char *name);

/* Far memory the song takes, in bytes */
extern uint32_t g_song_bytes;

#endif
