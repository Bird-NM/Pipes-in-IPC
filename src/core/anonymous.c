#include "ipc.h"
#include <ctype.h>
#include <errno.h>
#include <inttypes.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static void invalid(void) {
    errno = EINVAL;
    fail("input");
}
static int64_t add(int64_t a, int64_t b) {
    if ((b > 0 && a > INT64_MAX - b) || (b < 0 && a < INT64_MIN - b)) {
        errno = ERANGE;
        fail("sum");
    }
    return a + b;
}
static int numbers(const char *s, int64_t *sum, int count_only) {
    int n = 0;
    *sum = 0;
    while (*s) {
        if (isspace((unsigned char)*s)) {
            s++;
            continue;
        }
        char *end;
        errno = 0;
        intmax_t value = strtoimax(s, &end, 10);
        if (errno || end == s || (*end && !isspace((unsigned char)*end)))
            invalid();
        if (!count_only)
            *sum = add(*sum, value);
        n++;
        s = end;
    }
    return n;
}
static void transform(int op, const char *in, char *out) {
    size_t n = strlen(in);
    int64_t total;
    switch (op) {
    case 0:
        memcpy(out, in, n + 1);
        break;
    case 1:
        for (size_t i = 0; i <= n; i++)
            out[i] = (char)toupper((unsigned char)in[i]);
        break;
    case 2: {
        size_t at = 0;
        while (n) {
            size_t pos = n - 1;
            while (pos && ((unsigned char)in[pos] & 0xc0) == 0x80)
                pos--;
            memcpy(out + at, in + pos, n - pos);
            at += n - pos;
            n = pos;
        }
        out[at] = 0;
        break;
    }
    case 3:
        snprintf(out, LIMIT + 1, "%zu bytes", n);
        break;
    case 4:
        if (numbers(in, &total, 0) != 2)
            invalid();
        snprintf(out, LIMIT + 1, "%" PRId64, total);
        break;
    default:
        invalid();
    }
}
static void control(int fd, char expected) {
    char c;
    if (!ready(fd, fd == 0 ? 120000 : 245000)) {
        errno = ETIMEDOUT;
        fail("step");
    }
    ssize_t rc;
    do {
        check_stop();
        rc = read(fd, &c, 1);
    } while (rc < 0 && errno == EINTR);
    if (rc != 1 || c != expected) {
        errno = ECANCELED;
        fail("step");
    }
}
static void notify(int fd) {
    if (write(fd, "R", 1) != 1)
        fail("gate");
    close_fd(fd);
}
static int exchange(const char *mode, int opt, const char *input) {
    bool two = !strcmp(mode, "two"), block = !strcmp(mode, "block"),
         manual = !strcmp(mode, "one") && opt == 1;
    size_t len = strlen(input);
    if (manual && len > 512) {
        errno = EMSGSIZE;
        fail("manual");
    }
    if (manual)
        alarm(250);
    int a = channel("Request");
    int b = two ? channel("Response") : -1;
    int gate = (manual || block) ? channel("Control") : -1;
    int r = endfd(a, 0), w = endfd(a, 1), back = two ? endfd(b, 0) : -1,
        reply = two ? endfd(b, 1) : -1;
    int gr = gate >= 0 ? endfd(gate, 0) : -1, gw = gate >= 0 ? endfd(gate, 1) : -1;
    char data[LIMIT + 1], out[LIMIT + 1];
    pid_t pid = launch("Child");
    if (!pid) {
        close(STDIN_FILENO);
        keep(r, reply, manual ? gr : gw);
        if (manual) {
            alarm(250);
            control(gr, 'R');
            close_fd(gr);
        }
        if (block && opt < 0) {
            if (nonblock(r))
                fail("fcntl");
            emit(INFO, "nonblock", r, 0, 0, "O_NONBLOCK");
            ssize_t rc = read(r, data, 1);
            int err = errno;
            if (rc != -1 || (err != EAGAIN && err != EWOULDBLOCK))
                fail("empty");
            emit(WARNING, "read", r, rc, err, "EAGAIN • empty pipe");
        }
        int64_t start = now_us();
        emit(INFO, "waiting", r, 0, 0,
             block && opt < 0 ? "Waiting for I/O • poll()" : "Calling read()");
        if (block)
            notify(gw);
        if (block && opt < 0) {
            int rc = ready(r, 15000);
            emit(INFO, "poll", r, rc, 0, "Read readiness");
            if (!rc)
                _exit(1);
        }
        size_t n = receive(r, data, sizeof data);
        emit(INFO, "received", r, now_us() - start, 0, "Wait + read • %zu B", n);
        close_fd(r);
        if (two) {
            transform(opt, data, out);
            send_bytes(reply, out, strlen(out));
            close_fd(reply);
        } else
            result(data, n);
        _exit(0);
    }
    keep(w, back, manual ? gw : gr);
    if (manual) {
        emit(INFO, "stage", w, 1, 0, "Ready to write");
        control(0, 'W');
    }
    if (block) {
        control(gr, 'R');
        close_fd(gr);
        ready(-1, opt < 0 ? -opt - 1 : opt);
    }
    int64_t sent_at = now_us();
    send_bytes(w, input, len);
    close_fd(w);
    if (manual) {
        emit(INFO, "stage", gw, 2, 0, "Ready to read");
        control(0, 'R');
        notify(gw);
    }
    size_t n = 0;
    if (two) {
        n = receive(back, data, sizeof data);
        emit(INFO, "response", back, now_us() - sent_at, 0, "Request to reply (µs)");
        close_fd(back);
    }
    if (reap(pid))
        return 1;
    if (two)
        result(data, n);
    return 0;
}
static int multi(int workers, const char *input) {
    if (workers < 2 || workers > 8)
        invalid();
    int64_t total = 0;
    int count = numbers(input, &total, 1);
    if (!count)
        invalid();
    int a[8], b[8];
    pid_t pid[8];
    char role[32], buf[LIMIT + 1];
    for (int i = 0; i < workers; i++) {
        snprintf(role, sizeof role, "Job %d", i + 1);
        a[i] = channel(role);
        snprintf(role, sizeof role, "Sum %d", i + 1);
        b[i] = channel(role);
    }
    for (int i = 0; i < workers; i++) {
        snprintf(role, sizeof role, "Worker %d", i + 1);
        pid[i] = launch(role);
        if (!pid[i]) {
            int r = endfd(a[i], 0), w = endfd(b[i], 1);
            close(STDIN_FILENO);
            keep(r, w, -1);
            size_t n = receive(r, buf, sizeof buf);
            emit(INFO, "input", r, n, 0, "%s", buf);
            numbers(buf, &total, 0);
            snprintf(buf, sizeof buf, "%" PRId64, total);
            send_bytes(w, buf, strlen(buf));
            emit(SUCCESS, "subtotal", w, total, 0, "%s", buf);
            keep(-1, -1, -1);
            _exit(0);
        }
    }
    for (int i = 0; i < workers; i++) {
        close_fd(endfd(a[i], 0));
        close_fd(endfd(b[i], 1));
    }
    keep(-2, -1, -1);
    const char *p = input;
    for (int i = 0; i < workers; i++) {
        const char *begin = p;
        int items = count / workers + (i < count % workers);
        for (int j = 0; j < items; j++) {
            while (isspace((unsigned char)*p))
                p++;
            while (*p && !isspace((unsigned char)*p))
                p++;
        }
        send_bytes(endfd(a[i], 1), begin, (size_t)(p - begin));
        close_fd(endfd(a[i], 1));
    }
    for (int i = 0; i < workers; i++) {
        int r = endfd(b[i], 0);
        receive(r, buf, sizeof buf);
        close_fd(r);
        int64_t value;
        if (reap(pid[i]) || numbers(buf, &value, 0) != 1)
            return 1;
        total = add(total, value);
    }
    snprintf(buf, sizeof buf, "%" PRId64, total);
    result(buf, strlen(buf));
    return 0;
}
int anonymous(const char *mode, int option, const char *input) {
    if (!strcmp(mode, "multi"))
        return multi(option, input);
    if (strcmp(mode, "one") && strcmp(mode, "two") && strcmp(mode, "block"))
        invalid();
    return exchange(mode, option, input);
}
