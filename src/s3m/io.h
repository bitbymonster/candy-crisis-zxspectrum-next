/* Reading files: esxDOS on the Next (next_io.c), stdio in the host build. */
#ifndef IO_H
#define IO_H

#include <stdbool.h>
#include <stdint.h>

bool io_open(const char *name);
void io_close(void);
/* (bytes read: fewer at the end of the file) */
uint16_t io_read(void *dst, uint16_t n);
bool io_seek(uint32_t pos);
uint32_t io_size(void);

#endif
