#define _GNU_SOURCE
#include <fcntl.h>
#include <link.h>
#include <stdarg.h>
#include <signal.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static int (*host_open)(const char *, int, ...);

static int traced_open(const char *path, int flags, ...)
{
    int mode = 0;
    if (flags & O_CREAT) {
        va_list arguments;
        va_start(arguments, flags);
        mode = va_arg(arguments, int);
        va_end(arguments);
    }
    if (!strstr(path, "/inference.library"))
        return host_open(path, flags, mode);
    const char *entry = (flags & O_ACCMODE) == O_RDWR ? "audit open O_RDWR\n" : "audit open O_RDONLY\n";
    write(STDERR_FILENO, entry, strlen(entry));
    if (getenv("AROS_DIAG_RDONLY") && (flags & O_ACCMODE) == O_RDWR) {
        flags = (flags & ~O_ACCMODE) | O_RDONLY;
        static const char override[] = "audit forcing O_RDONLY\n";
        write(STDERR_FILENO, override, sizeof(override) - 1);
    }
    sigset_t blocked, old;
    const char *mask = getenv("AROS_DIAG_MASK");
    if (mask) {
        sigemptyset(&blocked);
        if (strchr(mask, 'a')) sigaddset(&blocked, SIGALRM);
        if (strchr(mask, 'v')) sigaddset(&blocked, SIGVTALRM);
        if (strchr(mask, 'i')) sigaddset(&blocked, SIGIO);
        sigprocmask(SIG_BLOCK, &blocked, &old);
    }
    const int fd = host_open(path, flags, mode);
    const char *result = fd < 0 ? "audit open error\n" : "audit open success\n";
    write(STDERR_FILENO, result, strlen(result));
    if (mask) sigprocmask(SIG_SETMASK, &old, NULL);
    return fd;
}

unsigned int la_version(unsigned int version)
{
    return version;
}

unsigned int la_objopen(struct link_map *map, Lmid_t ns, uintptr_t *cookie)
{
    return LA_FLG_BINDTO | LA_FLG_BINDFROM;
}

uintptr_t la_symbind64(Elf64_Sym *sym, unsigned int index, uintptr_t *from,
                       uintptr_t *to, unsigned int *flags, const char *name)
{
    if (!strcmp(name, "open") && (*flags & LA_SYMB_DLSYM)) {
        host_open = (void *)sym->st_value;
        return (uintptr_t)traced_open;
    }
    return sym->st_value;
}
