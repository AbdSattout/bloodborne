#include "port.h"
PORT_RESOLVE(runtime_file_resolve)
PORT(const char *, runtime_file_user_dir, (void), ())
PORT(void, runtime_file_configure, (const char *app0, const char *user), (app0, user))
PORT(int, runtime_file_translate, (const char *guest, char *out, size_t size), (guest, out, size))
PORT(int64_t, runtime_file_open, (const char *path, int flags, int mode), (path, flags, mode))
PORT(int64_t, runtime_file_close, (int fd), (fd))
PORT(int64_t, runtime_file_read, (int fd, void *buffer, uint64_t size), (fd, buffer, size))
PORT(void, runtime_file_report, (void), ())
