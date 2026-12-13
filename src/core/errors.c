#include "ipc.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static volatile sig_atomic_t broken;
static void caught(int sig) { broken = sig; }
static int deadlock(int a) {
    int b = channel("Return");
    int sync = channel("Control");
    pid_t pid[2];
    for (int i = 0; i < 2; i++) {
        pid[i] = launch(i ? "Reader B" : "Reader A");
        if (!pid[i]) {
            int r = endfd(i ? a : b, 0), w = endfd(i ? b : a, 1), gate = endfd(sync, 1);
            close(STDIN_FILENO);
            keep(r, w, gate);
            emit(WARNING, "waiting", r, 0, 0, "Both readers wait before writing");
            if (write(gate, "!", 1) != 1)
                fail("gate");
            char c;
            ssize_t n = read(r, &c, 1);
            emit(WARNING, "read", r, n, n < 0 ? errno : 0, "Wait ended");
            _exit(1);
        }
    }
    int gate = endfd(sync, 0);
    keep(gate, -1, -1);
    for (int i = 0; i < 2; i++) {
        char c;
        if (!ready(gate, 2000) || read(gate, &c, 1) != 1)
            return 1;
    }
    if (ready(gate, 1100))
        return 1;
    emit(WARNING, "poll", gate, 0, 0, "Watchdog timeout • breaking circular wait");
    for (int i = 0; i < 2; i++) {
        int rc = kill(pid[i], SIGTERM);
        emit(rc ? WARNING : INFO, "kill", -1, rc, rc ? errno : 0, "SIGTERM → %d", (int)pid[i]);
    }
    int first = reap(pid[0]), second = reap(pid[1]);
    if (first != 128 + SIGTERM && second != 128 + SIGTERM)
        return 1;
    result("Deadlock • watchdog timeout", strlen("Deadlock • watchdog timeout"));
    return 0;
}
int experiment(int opt) {
    int a = channel("Probe");
    if (opt == 4)
        return deadlock(a);
    int r = endfd(a, 0), w = endfd(a, 1);
    // Close the coordinator's copy before fork so EPIPE is deterministic.
    if (opt == 3)
        close_fd(r);
    pid_t pid = launch("Probe");
    if (pid) {
        keep(-1, -1, -1);
        return reap(pid) != 0;
    }
    close(STDIN_FILENO);
    keep(-2, -1, -1);
    char data[512] = {0}, summary[180];
    int fd = r, expected = 0;
    const char *call = "read", *name = "EOF";
    ssize_t rc;
    long total = 0;
    switch (opt) {
    case 0:
    case 1:
        expected = EAGAIN;
        name = "EAGAIN";
        if (opt) {
            fd = w;
            call = "write";
        }
        if (nonblock(fd) < 0)
            fail("fcntl");
        emit(INFO, "nonblock", fd, 0, 0, "O_NONBLOCK");
        if (!opt) {
            rc = read(r, data, 1);
            break;
        }
        while ((rc = write(w, data, sizeof data)) > 0) {
            total += rc;
            emit(DEBUG, "write", w, rc, 0, "Filled %ld B", total);
        }
        break;
    case 2:
        send_bytes(w, "abc", 3);
        close_fd(w);
        if (receive(r, data, sizeof data) != 3 || strcmp(data, "abc"))
            _exit(1);
        rc = read(r, data, 1);
        break;
    case 3:
        fd = w;
        call = "write";
        expected = EPIPE;
        name = "SIGPIPE + EPIPE";
        if (set_signal(SIGPIPE, caught))
            fail("sigaction");
        rc = write(w, data, 1);
        break;
    case 5:
        expected = EBADF;
        name = "EBADF";
        close_fd(r);
        rc = read(r, data, 1);
        break;
    default:
        _exit(2);
    }
    int err = rc < 0 ? errno : 0;
    bool ok = expected
                  ? (rc == -1 && (err == expected || (expected == EAGAIN && err == EWOULDBLOCK)))
                  : rc == 0;
    if (opt == 3) {
        ok = ok && broken == SIGPIPE;
        emit(ok ? WARNING : ERROR, "signal", fd, broken, 0, "SIGPIPE handler");
    }
    emit(ok ? WARNING : ERROR, call, fd, rc, err, "%s", err ? strerror(err) : "EOF");
    if (ok) {
        snprintf(summary, sizeof summary, "%s • %s() = %zd • errno %d", name, call, rc, err);
        if (opt == 1)
            snprintf(summary + strlen(summary), 80, " • %ld B written", total);
        result(summary, strlen(summary));
    }
    keep(-1, -1, -1);
    _exit(ok ? 0 : 1);
}
