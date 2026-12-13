#include "peer.h"
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#define CHECK(cond)                                                                                \
    do {                                                                                           \
        if (!(cond)) {                                                                             \
            fprintf(stderr, "FAIL %s:%d %s (errno %d)\n", __FILE__, __LINE__, #cond, errno);       \
            exit(1);                                                                               \
        }                                                                                          \
    } while (0)
static int runs;
static int descriptor_count(void) {
    int n = 0;
    for (int i = 0; i < 1024; i++)
        if (fcntl(i, F_GETFD) >= 0)
            n++;
    return n;
}
static char output[65536];
static int workers, exits, err, signum, stages, parent_stop;
static int64_t delay, written, received;
static void run(const char *name, int opt, const char *input, const char *expect, bool ok,
                int action) {
    int stream[2], cmd[2];
    CHECK(pipe(stream) == 0 && pipe(cmd) == 0);
    char arg[24];
    snprintf(arg, sizeof arg, "%d", opt);
    pid_t pid = fork();
    CHECK(pid >= 0);
    if (!pid) {
        if (dup2(stream[1], 1) < 0 || dup2(cmd[0], 0) < 0)
            _exit(120);
        close(stream[0]);
        close(stream[1]);
        close(cmd[0]);
        close(cmd[1]);
        execl("bin/ipc_worker", "ipc_worker", name, arg, input, (char *)NULL);
        _exit(127);
    }
    close(stream[1]);
    close(cmd[0]);
    output[0] = 0;
    workers = exits = err = signum = stages = parent_stop = 0;
    written = received = delay = 0;
    alarm(8);
    FILE *fp = fdopen(stream[0], "rb");
    CHECK(fp);
    Event e;
    while (fread(&e, sizeof e, 1, fp)) {
        CHECK(e.pid > 0 && e.ppid > 0);
        if (!strcmp(e.call, "fork") && e.value > 0)
            workers++;
        if (!strcmp(e.call, "waitpid"))
            exits++;
        if (!strcmp(e.call, "read"))
            received += e.bytes;
        if (!strcmp(e.call, "write"))
            written += e.bytes;
        if (!strcmp(e.call, "received"))
            delay = e.value;
        if (!strcmp(e.call, "signal"))
            signum = e.value;
        if (e.err)
            err = e.err;
        if (e.pid == pid && !strcmp(e.call, "stop"))
            parent_stop = e.err;
        if (!strcmp(e.call, "result")) {
            CHECK(strlen(output) + strlen(e.text) < sizeof output);
            strcat(output, e.text);
        }
        if (!strcmp(e.call, "stage")) {
            stages++;
            CHECK(e.value == stages && received == 0);
            CHECK(write(cmd[1], stages == 1 ? "W" : "R", 1) == 1);
        }
        if (action &&
            (!strcmp(e.call, "waiting") || (!strcmp(name, "two") && !strcmp(e.call, "fork")))) {
            CHECK(kill(pid, action) == 0);
            action = 0;
        }
    }
    CHECK(feof(fp) && !ferror(fp));
    fclose(fp);
    close(cmd[1]);
    int status;
    CHECK(waitpid(pid, &status, 0) == pid && WIFEXITED(status));
    if ((WEXITSTATUS(status) == 0) != ok || (expect && strcmp(expect, output))) {
        fprintf(stderr, "%s %d exit %d, got %.150s, errno %d\n", name, opt, WEXITSTATUS(status),
                output, err);
        exit(1);
    }
    CHECK(!action && workers == exits);
    alarm(0);
    runs++;
}
static int messages;
static char last[MSG_MAX + 1];
static void message(int pid, const char *name, const char *text, void *user) {
    CHECK(pid == getpid() && !strcmp(name, "Lan") && user == NULL);
    strcpy(last, text);
    messages++;
}
static void cycle(Peer *a, Peer *b) {
    for (int i = 0; i < 10; i++) {
        peer_tick(a);
        peer_tick(b);
    }
}
static void peers(void) {
    alarm(6);
    char dir[] = "/tmp/studio-test-XXXXXX";
    CHECK(mkdtemp(dir));
    Fifo f = {0}, g = {0}, bad = {0};
    Peer a, b;
    CHECK(fifo_create(&bad, dir, "../bad") < 0);
    CHECK(!chmod(dir, 0755));
    CHECK(fifo_create(&bad, dir, "forbidden") < 0 && errno == EACCES);
    CHECK(!chmod(dir, 0700));
    CHECK(!fifo_create(&f, dir, "A"));
    CHECK(fifo_create(&bad, dir, "A") < 0 && errno == EEXIST);
    CHECK(!fifo_create(&g, dir, "B"));
    CHECK(peer_init(&a, dir, NULL, NULL, NULL) < 0);
    for (int i = 0; i < 2; i++) {
        CHECK(!peer_init(&a, NULL, f.path, NULL, NULL));
        CHECK(!peer_init(&b, f.path, NULL, message, NULL));
        peer_tick(i ? &b : &a);
        CHECK(!a.connected && !b.connected);
        cycle(&a, &b);
        CHECK(a.connected && b.connected);
        CHECK(!peer_send(&a, "Lan", "Hello"));
        cycle(&a, &b);
        CHECK(!strcmp(last, "Hello"));
        peer_close(&b);
        peer_tick(&a);
        CHECK(!a.connected);
        peer_close(&a);
    }
    CHECK(!peer_init(&a, f.path, g.path, message, NULL));
    CHECK(!peer_init(&b, g.path, f.path, message, NULL));
    cycle(&a, &b);
    CHECK(a.connected && b.connected);
    char large[MSG_MAX + 1];
    memset(large, 'Z', MSG_MAX);
    large[MSG_MAX] = 0;
    messages = 0;
    for (int i = 0; i < 25; i++) {
        const char *s = i == 5 ? large : "Tiếng Việt • chào bạn";
        CHECK(!peer_send(i % 2 ? &b : &a, "Lan", s));
        cycle(&a, &b);
        CHECK(!strcmp(last, s) && messages == i + 1);
    }
    // Split one frame at the header and coalesce two more in one write.
    CHECK(!peer_send(&a, "Lan", "split"));
    unsigned char frames[64];
    size_t len = a.size;
    CHECK(3 * len <= sizeof frames);
    for (int i = 0; i < 3; i++)
        memcpy(frames + i * len, a.output, len);
    CHECK(write(a.out, frames, 3) == 3);
    peer_tick(&b);
    CHECK(messages == 25);
    CHECK(write(a.out, frames + 3, 3 * len - 3) == (ssize_t)(3 * len - 3));
    peer_tick(&b);
    CHECK(messages == 28 && !strcmp(last, "split"));
    peer_close(&a);
    peer_tick(&b);
    CHECK(!b.connected);
    CHECK(!peer_init(&a, f.path, g.path, message, NULL));
    cycle(&a, &b);
    CHECK(a.connected && b.connected);
    CHECK(!peer_send(&b, "Lan", "back"));
    cycle(&a, &b);
    CHECK(!strcmp(last, "back"));
    peer_close(&a);
    peer_close(&b);
    char path[512];
    strcpy(path, f.path);
    CHECK(!fifo_delete(&f) && peer_init(&a, path, NULL, NULL, NULL) < 0 && errno == ENOENT);
    CHECK(!peer_init(&a, g.path, NULL, message, NULL));
    peer_tick(&a);
    CHECK(unlink(g.path) == 0);
    peer_tick(&a);
    CHECK(a.in == -1 && a.error == ENOENT);
    peer_close(&a);
    int fd = open(g.path, O_CREAT | O_EXCL | O_WRONLY, 0600);
    CHECK(fd >= 0);
    close(fd);
    CHECK(fifo_delete(&g) < 0 && access(g.path, F_OK) == 0);
    CHECK(!unlink(g.path) && !rmdir(dir));
    alarm(0);
}
int main(void) {
    int initial = descriptor_count();
    char big[LIMIT + 1];
    memset(big, 'a', LIMIT);
    big[LIMIT] = 0;
    for (int repeat = 0; repeat < 2; repeat++) {
        run("one", 0, "hello", "hello", true, 0);
        CHECK(written == 5 && received == 5);
        run("one", 0, "", "", true, 0);
        run("one", 0, big, big, true, 0);
        CHECK(written == LIMIT && received == LIMIT);
        run("one", 1, "step", "step", true, 0);
        CHECK(stages == 2);
        run("two", 0, big, big, true, 0);
        run("two", 1, "hello", "HELLO", true, 0);
        run("two", 2, "Aạ", "ạA", true, 0);
        run("two", 3, "abc", "3 bytes", true, 0);
        run("two", 4, "15 25", "40", true, 0);
        run("two", 4, "10 x", NULL, false, 0);
        run("two", 4, "9223372036854775807 1", NULL, false, 0);
        run("two", 0, big, NULL, false, SIGALRM);
        CHECK(parent_stop == ETIMEDOUT);
        for (int n = 2; n <= 8; n *= 2) {
            run("multi", n, "1 2 3 4 5 6 7 8", "36", true, 0);
            CHECK(workers == n);
        }
        run("multi", 2, "9223372036854775807 1", NULL, false, 0);
        run("block", 150, "delay", "delay", true, 0);
        CHECK(delay >= 140000);
        run("block", -51, "later", "later", true, 0);
        CHECK(err == EAGAIN || err == EWOULDBLOCK);
        run("block", 10000, "cancel", NULL, false, SIGTERM);
        run("shell", 0, ".", NULL, true, 0);
        CHECK(atoi(output) > 0);
        run("shell", 1, ".", NULL, true, 0);
        CHECK(strstr(output, "Makefile"));
        run("shell", 2, "pipe", NULL, true, 0);
        CHECK(atoi(output) == 2);
        run("shell", 3, "z\na\nz\n", "a\nz\n", true, 0);
        const char *expected[] = {"EAGAIN", "EAGAIN", "EOF", "EPIPE", "timeout", "EBADF"};
        for (int i = 0; i < 6; i++) {
            run("error", i, "", NULL, true, 0);
            CHECK(strstr(output, expected[i]));
            if (i == 1)
                CHECK(written > 0);
            if (i == 3)
                CHECK(signum == SIGPIPE && err == EPIPE);
        }
        peers();
        CHECK(waitpid(-1, NULL, WNOHANG) == -1 && errno == ECHILD);
        CHECK(descriptor_count() == initial);
        printf("PASS round %d • %d worker sessions cumulative • FIFO, chat, cleanup\n", repeat + 1,
               runs);
    }
}
