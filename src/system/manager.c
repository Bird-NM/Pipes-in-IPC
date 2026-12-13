#include "ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    int fd[2];
    char name[32];
} Channel;
static Channel channels[20];
static int count;
static pid_t children[8];
static int used;
static volatile sig_atomic_t stopped, requested;
static void request(int sig) { requested = sig; }
static bool child, cleaning;
static void interrupt(int sig) { stopped = sig; }
void fail(const char *what) {
    int e = errno;
    emit(ERROR, what, -1, -1, e, "%s", strerror(e));
    if (!child)
        cleanup();
    _exit(1);
}
void manager_init(void) {
    if (set_signal(SIGPIPE, SIG_IGN) || set_signal(SIGTERM, interrupt) ||
        set_signal(SIGUSR1, request) || set_signal(SIGINT, interrupt) ||
        set_signal(SIGALRM, interrupt) || cloexec(1))
        fail("init");
    alarm(20);
}
void check_stop(void) {
    if (requested && !child && !cleaning) {
        requested = 0;
        pid_t target;
        struct pollfd control = {0, POLLIN, 0};
        if (poll(&control, 1, 0) > 0 && read(0, &target, sizeof target) == sizeof target &&
            target > 0) {
            for (int i = 0; i < used; i++)
                if (children[i] == target) {
                    int rc = kill(target, SIGTERM);
                    if (used == 1 && rc == 0)
                        stopped = SIGTERM;
                    emit(rc ? WARNING : INFO, "kill", -1, rc, rc ? errno : 0, "Stop child %d",
                         (int)target);
                }
        }
    }
    if (stopped && !cleaning) {
        errno = stopped == SIGALRM ? ETIMEDOUT : ECANCELED;
        fail("stop");
    }
}
int channel(const char *name) {
    if (count >= 20) {
        errno = EMFILE;
        fail("pipe");
    }
    Channel *c = &channels[count];
    if (pipe(c->fd) < 0)
        fail("pipe");
    count++;
    snprintf(c->name, sizeof c->name, "%s", name);
    if (cloexec(c->fd[0]) || cloexec(c->fd[1]))
        fail("fcntl");
    emit(INFO, "pipe", c->fd[0], 0, 0, "%s  R%d  W%d", name, c->fd[0], c->fd[1]);
    return count - 1;
}
int endfd(int index, int side) { return channels[index].fd[side]; }
void close_fd(int fd) {
    if (fd < 0)
        return;
    for (int i = 0; i < count; i++)
        for (int j = 0; j < 2; j++)
            if (channels[i].fd[j] == fd) {
                channels[i].fd[j] = -1;
                int rc = close(fd);
                emit(rc ? ERROR : DEBUG, "close", fd, rc, rc ? errno : 0, "%s", channels[i].name);
                return;
            }
}
void keep(int a, int b, int c) {
    for (int i = 0; i < count; i++)
        for (int j = 0; j < 2; j++) {
            int fd = endfd(i, j);
            if (fd < 0)
                continue;
            if (fd == a || fd == b || fd == c || a == -2)
                emit(DEBUG, "endpoint", fd, j, 0, "%s", channels[i].name);
            else
                close_fd(fd);
        }
}
pid_t launch(const char *name) {
    check_stop();
    if (used >= 8) {
        errno = EAGAIN;
        fail("fork");
    }
    pid_t pid = fork();
    if (pid < 0)
        fail("fork");
    if (pid == 0) {
        child = true;
        used = 0;
        events(1, name);
        if (set_signal(SIGTERM, SIG_DFL) || set_signal(SIGALRM, SIG_DFL) ||
            set_signal(SIGINT, SIG_DFL))
            fail("signal");
        alarm(20);
        emit(INFO, "fork", -1, 0, 0, "Running");
    } else {
        children[used++] = pid;
        emit(INFO, "fork", -1, pid, 0, "%s", name);
    }
    return pid;
}
static int collect(pid_t pid, int flags) {
    int status;
    pid_t rc = waitpid(pid, &status, flags);
    if (rc < 0 && errno == EINTR)
        return -1;
    if (rc < 0) {
        int error = errno;
        for (int i = 0; i < used; i++)
            if (children[i] == pid)
                children[i] = 0;
        emit(ERROR, "waitpid", -1, -1, error, "%s", strerror(error));
        return 1;
    }
    if (!rc)
        return -1;
    for (int i = 0; i < used; i++)
        if (children[i] == pid)
            children[i] = 0;
    int code = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    emit(code ? WARNING : INFO, "waitpid", -1, pid, 0, "%d", code);
    return code;
}
int reap(pid_t pid) {
    int status;
    do {
        check_stop();
        status = collect(pid, 0);
    } while (status < 0);
    return status;
}
void cleanup(void) {
    cleaning = true;
    alarm(0);
    for (int i = 0; i < used; i++)
        if (children[i] > 0) {
            int rc = kill(children[i], SIGTERM);
            emit(rc ? WARNING : INFO, "kill", -1, rc, rc ? errno : 0, "SIGTERM → %d",
                 (int)children[i]);
        }
    keep(-1, -1, -1);
    int64_t deadline = now_us() + 400000;
    for (int i = 0; i < used; i++) {
        while (children[i] > 0 && collect(children[i], WNOHANG) < 0) {
            if (now_us() >= deadline) {
                if (kill(children[i], SIGKILL) < 0 && errno != ESRCH)
                    emit(ERROR, "kill", -1, -1, errno, "SIGKILL");
                reap(children[i]);
                break;
            }
            poll(NULL, 0, 10);
        }
    }
}
int ready(int fd, int ms) {
    int64_t until = now_us() + ms * 1000LL;
    struct pollfd p = {fd, POLLIN, 0};
    for (;;) {
        check_stop();
        int64_t left = until - now_us();
        int slice = left > 0 ? (int)((left + 999) / 1000) : 0;
        if (slice > 100)
            slice = 100;
        int rc = poll(&p, fd < 0 ? 0 : 1, slice);
        if (!rc && now_us() < until)
            continue;
        if (rc < 0 && errno == EINTR)
            continue;
        if (rc < 0)
            fail("poll");
        return rc;
    }
}
void send_bytes(int fd, const void *data, size_t n) {
    const char *s = data;
    while (n) {
        check_stop();
        ssize_t k = write(fd, s, n);
        if (k < 0 && errno == EINTR)
            continue;
        if (k <= 0)
            fail("write");
        emit(INFO, "write", fd, k, 0, "Sent %zd B", k);
        s += k;
        n -= (size_t)k;
    }
}
size_t receive(int fd, char *buf, size_t cap) {
    size_t total = 0;
    while (total < cap) {
        check_stop();
        size_t left = cap - total;
        ssize_t n = read(fd, buf + total, left < 256 ? left : 256);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            if (!ready(fd, 15000)) {
                errno = ETIMEDOUT;
                fail("poll");
            }
            continue;
        }
        if (n < 0)
            fail("read");
        emit(DEBUG, "read", fd, n, 0, n ? "Received %zd B" : "EOF", n);
        if (!n) {
            buf[total] = 0;
            return total;
        }
        total += (size_t)n;
    }
    errno = EMSGSIZE;
    fail("read");
    return 0;
}
void result(const char *s, size_t n) {
    do {
        int len = n > 380 ? 380 : (int)n;
        while (len > 0 && (size_t)len < n && ((unsigned char)s[len] & 0xc0) == 0x80)
            len--;
        if (!len && n)
            len = n > 380 ? 380 : (int)n;
        emit(SUCCESS, "result", -1, len, 0, "%.*s", len, s);
        s += len;
        n -= len;
    } while (n);
}
