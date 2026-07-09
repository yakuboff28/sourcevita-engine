// Implementation-only stubs/funcs — no struct, no class, no header needed
#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>

// ============================================================
// FILE* compatibility layer for Vita3K.
// newlib's fopen() fails for app0:/ paths, and fdopen() is
// stubbed. We wrap all stdio FILE* functions to use low-level
// open()/read()/write()/close()/lseek() via --wrap linker flag.
//
// Our "FILE*" is actually a pointer to a small struct { int fd; }.
// Wrapped fread/fwrite/fclose/fseek/ftell unwrap the fd and
// call the corresponding posix function.
// ============================================================

struct VitaFile {
    int fd;
};

extern "C" FILE *__wrap_fopen(const char *path, const char *mode)
{
    int flags = 0;
    switch (mode[0]) {
    case 'r': flags = O_RDONLY; break;
    case 'w': flags = O_WRONLY | O_CREAT | O_TRUNC; break;
    case 'a': flags = O_WRONLY | O_CREAT | O_APPEND; break;
    default:  return NULL;
    }
    if (strchr(mode, '+')) {
        flags &= ~(O_RDONLY | O_WRONLY);
        flags |= O_RDWR;
    }

    int fd = open(path, flags, 0666);
    if (fd < 0)
        return NULL;

    VitaFile *vf = (VitaFile *)malloc(sizeof(VitaFile));
    if (!vf) { close(fd); return NULL; }
    vf->fd = fd;
    return (FILE *)vf;
}

extern "C" size_t __wrap_fread(void *buf, size_t size, size_t nmemb, FILE *fp)
{
    if (!fp || !buf || !size) return 0;
    VitaFile *vf = (VitaFile *)fp;
    size_t total = size * nmemb;
    size_t done = 0;
    while (done < total) {
        ssize_t n = read(vf->fd, (char*)buf + done, total - done);
        if (n < 0) return 0;          // error
        if (n == 0) break;            // EOF
        done += (size_t)n;
    }
    return done / size;
}

extern "C" size_t __wrap_fwrite(const void *buf, size_t size, size_t nmemb, FILE *fp)
{
    if (!fp || !buf) return 0;
    VitaFile *vf = (VitaFile *)fp;
    ssize_t n = write(vf->fd, buf, size * nmemb);
    if (n < 0) return 0;
    return (size_t)n / size;
}

extern "C" int __wrap_fclose(FILE *fp)
{
    if (!fp) return EOF;
    VitaFile *vf = (VitaFile *)fp;
    int ret = close(vf->fd);
    free(vf);
    return ret;
}

extern "C" int __wrap_fseek(FILE *fp, long offset, int whence)
{
    if (!fp) return -1;
    VitaFile *vf = (VitaFile *)fp;
    off_t ret = lseek(vf->fd, offset, whence);
    return (ret == (off_t)-1) ? -1 : 0;
}

extern "C" long __wrap_ftell(FILE *fp)
{
    if (!fp) return -1;
    VitaFile *vf = (VitaFile *)fp;
    off_t ret = lseek(vf->fd, 0, SEEK_CUR);
    return (long)ret;
}

extern "C" int __wrap_feof(FILE *fp)
{
    // Simplified: not easily determinable without maintaining state.
    // Most callers check feof after a failed fread.
    return 0;
}

extern "C" int __wrap_ferror(FILE *fp)
{
    return 0;
}
