#include "peer.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

static bool owned(const struct stat *s) {
    return S_ISFIFO(s->st_mode) && s->st_uid == getuid() && s->st_nlink == 1;
}
static bool matches(const Fifo *f, const struct stat *s) {
    return owned(s) && s->st_dev == f->id.st_dev && s->st_ino == f->id.st_ino;
}
static int valid(const Fifo *f) {
    struct stat st;
    if (lstat(f->path, &st) < 0)
        return -1;
    if (!matches(f, &st)) {
        errno = ESTALE;
        return -1;
    }
    return 0;
}
int fifo_create(Fifo *f, const char *dir, const char *name) {
    struct stat st;
    if (lstat(dir, &st) < 0)
        return -1;
    if (!S_ISDIR(st.st_mode) || st.st_uid != getuid() || (st.st_mode & 077)) {
        errno = EACCES;
        return -1;
    }
    if (!*name ||
        strspn(name, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-") !=
            strlen(name)) {
        errno = EINVAL;
        return -1;
    }
    Fifo tmp = {0};
    if (snprintf(tmp.path, sizeof tmp.path, "%s/%s", dir, name) >= (int)sizeof tmp.path) {
        errno = ENAMETOOLONG;
        return -1;
    }
    if (mkfifo(tmp.path, 0600) < 0)
        return -1;
    if (lstat(tmp.path, &tmp.id) < 0 || !owned(&tmp.id))
        return -1;
    *f = tmp;
    return 0;
}
int fifo_delete(Fifo *f) {
    if (!*f->path)
        return 0;
    if (valid(f) < 0 || unlink(f->path) < 0)
        return -1;
    f->path[0] = 0;
    return 0;
}
static int bind_path(Fifo *f, const char *s) {
    if (!s || !*s)
        return 0;
    if (strlen(s) >= sizeof f->path) {
        errno = ENAMETOOLONG;
        return -1;
    }
    strcpy(f->path, s);
    if (lstat(s, &f->id) < 0)
        return -1;
    if (!owned(&f->id)) {
        errno = EINVAL;
        return -1;
    }
    return 0;
}
int peer_init(Peer *p, const char *rx, const char *tx, Message message, void *user) {
    *p = (Peer){.in = -1, .out = -1, .message = message, .user = user};
    if (set_signal(SIGPIPE, SIG_IGN) || bind_path(&p->rx, rx) || bind_path(&p->tx, tx))
        return -1;
    return 0;
}
static int endpoint(Fifo *f, int mode) {
    if (valid(f) < 0)
        return -1;
    int fd = open(f->path, mode | O_NONBLOCK | O_NOFOLLOW | O_CLOEXEC);
    if (fd < 0)
        return -1;
    struct stat st;
    if (fstat(fd, &st) || !matches(f, &st)) {
        close(fd);
        errno = ESTALE;
        return -1;
    }
    emit(INFO, "open", fd, fd, 0, "%s", f->path);
    const char *base = strrchr(f->path, '/');
    emit(DEBUG, "endpoint", fd, mode == O_WRONLY, 0, "%s", base ? base + 1 : f->path);
    emit(DEBUG, "nonblock", fd, 0, 0, "O_NONBLOCK");
    return fd;
}
static void drop(int *fd) {
    if (*fd < 0)
        return;
    int rc = close(*fd);
    emit(rc ? ERROR : DEBUG, "close", *fd, rc, rc ? errno : 0, "FIFO");
    *fd = -1;
}
void peer_close(Peer *p) {
    drop(&p->out);
    drop(&p->in);
    p->hello = p->connected = false;
    p->remote = 0;
    p->used = p->size = p->sent = 0;
}
static void offline(Peer *p, int err) {
    if (err != p->error || p->connected)
        emit(WARNING, "offline", -1, -1, err, "%s", strerror(err));
    p->error = err;
    peer_close(p);
}
// Big-endian body length, name length, frame type and PID, then UTF-8 bytes.
static void frame(Peer *p, const char *name, const char *body, bool hello) {
    size_t n = strlen(body), m = strlen(name);
    unsigned char *b = p->output;
    b[0] = n >> 8;
    b[1] = n;
    b[2] = m;
    b[3] = hello ? 'H' : 'M';
    uint32_t pid = getpid();
    for (int i = 0; i < 4; i++)
        b[4 + i] = pid >> (24 - 8 * i);
    memcpy(b + 8, name, m);
    memcpy(b + 8 + m, body, n);
    p->size = 8 + m + n;
    p->sent = 0;
    p->started = now_us();
}
int peer_send(Peer *p, const char *name, const char *body) {
    if (!p->connected || p->out < 0) {
        errno = ENOTCONN;
        return -1;
    }
    if (p->size) {
        errno = EAGAIN;
        return -1;
    }
    if (!*name || strlen(name) > 63 || !*body || strlen(body) > MSG_MAX) {
        errno = EMSGSIZE;
        return -1;
    }
    frame(p, name, body, false);
    return 0;
}
static bool decode(Peer *p) {
    unsigned char *b = p->input;
    while (p->used >= 8) {
        size_t n = b[0] * 256 + b[1], m = b[2], len = 8 + n + m;
        if (n > MSG_MAX || m > 63 || (b[3] != 'H' && b[3] != 'M'))
            return false;
        if (p->used < len)
            break;
        uint32_t pid = 0;
        for (int i = 0; i < 4; i++)
            pid = (pid << 8) | b[4 + i];
        if (!pid || pid > INT32_MAX || memchr(b + 8, 0, m + n))
            return false;
        if (b[3] == 'H') {
            if (m || n)
                return false;
            // A peer may restart between ticks, before the old EOF is observable.
            if (p->remote && p->remote != (int)pid && p->out >= 0) {
                if (p->size)
                    return false;
                frame(p, "", "", true);
                p->connected = p->hello = false;
            }
            p->remote = (int)pid;
            emit(INFO, "hello", p->in, pid, 0, "Peer PID %u", pid);
        } else {
            if (!n || !m || p->remote != (int)pid)
                return false;
            char name[64], text[MSG_MAX + 1];
            memcpy(name, b + 8, m);
            name[m] = 0;
            memcpy(text, b + 8 + m, n);
            text[n] = 0;
            if (p->message)
                p->message(pid, name, text, p->user);
            emit(SUCCESS, "message", p->in, n, 0, "%s • %s", name, text);
        }
        p->used -= len;
        memmove(b, b + len, p->used);
    }
    return true;
}
static bool again(void) { return errno == EINTR || errno == EAGAIN || errno == EWOULDBLOCK; }
void peer_tick(Peer *p) {
    bool rx = *p->rx.path, tx = *p->tx.path;
    if ((rx && valid(&p->rx)) || (tx && valid(&p->tx))) {
        offline(p, errno);
        return;
    }
    if (rx && p->in < 0) {
        p->in = endpoint(&p->rx, O_RDONLY);
        if (p->in < 0) {
            offline(p, errno);
            return;
        }
    }
    if (tx && p->out < 0) {
        p->out = endpoint(&p->tx, O_WRONLY);
        if (p->out >= 0)
            frame(p, "", "", true);
        else if (errno != ENXIO) {
            offline(p, errno);
            return;
        } else if (p->error != ENXIO) {
            p->error = ENXIO;
            emit(WARNING, "open", -1, -1, ENXIO, "Waiting for reader");
        }
    }
    if (p->out >= 0) {
        struct pollfd wd = {p->out, POLLOUT, 0};
        if (poll(&wd, 1, 0) > 0 && (wd.revents & (POLLERR | POLLHUP))) {
            offline(p, EPIPE);
            return;
        }
    }
    if (p->size) {
        ssize_t n = write(p->out, p->output + p->sent, p->size - p->sent);
        if (n < 0 && !again()) {
            int e = errno;
            emit(WARNING, "write", p->out, -1, e, "Peer disconnected");
            offline(p, e);
            return;
        }
        if (n > 0) {
            emit(INFO, "write", p->out, n, 0, "FIFO frame");
            p->sent += n;
            if (p->sent == p->size) {
                p->hello = true;
                p->size = p->sent = 0;
                emit(SUCCESS, "flushed", p->out, now_us() - p->started, 0, "Frame sent");
            }
        }
    }
    if (rx) {
        ssize_t n = read(p->in, p->input + p->used, sizeof p->input - p->used);
        if (n < 0 && !again()) {
            offline(p, errno);
            return;
        }
        if (!n && (p->remote || p->used)) {
            offline(p, ECONNRESET);
            return;
        }
        if (n > 0) {
            emit(INFO, "read", p->in, n, 0, "FIFO frame");
            p->used += n;
            if (!decode(p)) {
                offline(p, EPROTO);
                return;
            }
        }
    }
    if ((!tx || p->hello) && (!rx || p->remote)) {
        p->connected = true;
        p->error = 0;
    }
}
