#ifndef IPC_H
#define IPC_H
#if defined(__NetBSD__) && !defined(_NETBSD_SOURCE)
#define _NETBSD_SOURCE 1
#endif
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <sys/types.h>

enum Level { INFO, SUCCESS, WARNING, ERROR, DEBUG };
typedef struct {
    int64_t us, value;
    int pid, ppid, level, fd, err, bytes;
    char role[32], call[20], text[400];
} Event;

int64_t now_us(void);
int nonblock(int fd);
int cloexec(int fd);
int set_signal(int sig, void (*fn)(int));
void events(int fd, const char *role);
void emit(int level, const char *call, int fd, int64_t value, int err, const char *fmt, ...)
    __attribute__((format(printf, 6, 7)));
void fail(const char *what);
void manager_init(void);
void cleanup(void);
void check_stop(void);
int channel(const char *name);
int endfd(int index, int side);
void close_fd(int fd);
void keep(int first, int second, int third);
pid_t launch(const char *role);
int reap(pid_t pid);
int ready(int fd, int ms);
void send_bytes(int fd, const void *data, size_t n);
size_t receive(int fd, char *buf, size_t cap);
void result(const char *s, size_t n);
int anonymous(const char *mode, int option, const char *input);
int pipeline(int option, const char *arg);
int experiment(int option);
#define LIMIT 16384
#endif
