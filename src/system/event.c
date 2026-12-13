#include "ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

_Static_assert(sizeof(Event) <= 512, "telemetry must fit POSIX PIPE_BUF");
static int output = -1;
static char role[32];
int64_t now_us(void) {
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) < 0)
        return -1;
    return (int64_t)ts.tv_sec * 1000000 + ts.tv_nsec / 1000;
}
int nonblock(int fd) {
    int flags = fcntl(fd, F_GETFL);
    return flags < 0 ? -1 : fcntl(fd, F_SETFL, flags | O_NONBLOCK);
}
int cloexec(int fd) { return fcntl(fd, F_SETFD, FD_CLOEXEC); }
int set_signal(int sig, void (*fn)(int)) {
    struct sigaction sa = {0};
    sa.sa_handler = fn;
    sigemptyset(&sa.sa_mask);
    return sigaction(sig, &sa, NULL);
}
void events(int fd, const char *name) {
    output = fd;
    snprintf(role, sizeof role, "%s", name);
}
void emit(int level, const char *call, int fd, int64_t value, int err, const char *fmt, ...) {
    if (output < 0)
        return;
    int saved = errno;
    Event e = {.us = now_us(),
               .pid = getpid(),
               .ppid = getppid(),
               .fd = fd,
               .level = level,
               .value = value,
               .err = err};
    if (value > 0 && (!strcmp(call, "read") || !strcmp(call, "write")))
        e.bytes = (int)value;
    snprintf(e.role, sizeof e.role, "%s", role);
    snprintf(e.call, sizeof e.call, "%s", call);
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(e.text, sizeof e.text, fmt, ap);
    va_end(ap);
    ssize_t n;
    do
        n = write(output, &e, sizeof e);
    while (n < 0 && errno == EINTR);
    if (n != sizeof e && !(n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)))
        output = -1;
    errno = saved;
}
