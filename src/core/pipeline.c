#include "ipc.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int pipeline(int option, const char *arg) {
    const char *path = *arg ? arg : ".";
    if ((option == 0 || option == 1) && *path == '-') {
        errno = EINVAL;
        fail("path");
    }
    const char *cmd[][3][6] = {
        {{"ls", "-l", path}, {"wc", "-l"}},
        {{"ls", path}, {"sort"}},
        {{"printf", "%s\n", "pipe\nfork\npipe lab"}, {"grep", "-F", "-e", arg}, {"wc", "-l"}},
        {{"cat"}, {"sort"}, {"uniq"}}};
    if (option < 0 || option > 3) {
        errno = EINVAL;
        fail("pipeline");
    }
    int stages = option < 2 ? 2 : 3;
    int link[3];
    pid_t pid[3];
    int feed = option == 3 ? channel("Input") : -1;
    for (int i = 0; i < stages; i++) {
        char id[32];
        snprintf(id, sizeof id, "Stream %d", i + 1);
        link[i] = channel(id);
    }
    for (int i = 0; i < stages; i++) {
        const char **args = cmd[option][i];
        pid[i] = launch(args[0]);
        if (!pid[i]) {
            int in = i ? endfd(link[i - 1], 0) : (feed >= 0 ? endfd(feed, 0) : -1);
            int out = endfd(link[i], 1);
            keep(in, out, -1);
            int logfd = dup(1);
            if (logfd < 0 || cloexec(logfd))
                fail("dup");
            events(logfd, args[0]);
            if (in >= 0) {
                if (dup2(in, 0) < 0)
                    fail("dup2");
                emit(DEBUG, "dup2", in, 0, 0, "stdin");
                emit(DEBUG, "endpoint", 0, 0, 0, i ? "Stream %d" : "Input", i);
            } else {
                int nullfd = open("/dev/null", O_RDONLY);
                if (nullfd < 0 || dup2(nullfd, 0) < 0)
                    fail("open");
                if (nullfd != 0)
                    close(nullfd);
            }
            if (dup2(out, 1) < 0)
                fail("dup2");
            emit(DEBUG, "dup2", out, 1, 0, "stdout");
            emit(DEBUG, "endpoint", 1, 1, 0, "Stream %d", i + 1);
            keep(-1, -1, -1);
            if (set_signal(SIGPIPE, SIG_DFL))
                fail("sigaction");
            char source[24] = "/dev/null";
            if (in >= 0)
                snprintf(source, sizeof source, "FD %d", in);
            emit(INFO, "exec", 1, i, 0, "%s  stdin ← %s • stdout → FD %d", args[0], source, out);
            execvp(args[0], (char *const *)args);
            fail("execvp");
        }
    }
    int r = endfd(link[stages - 1], 0), w = feed >= 0 ? endfd(feed, 1) : -1;
    keep(r, w, -1);
    if (w >= 0) {
        send_bytes(w, arg, strlen(arg));
        close_fd(w);
    }
    char data[4097];
    for (;;) {
        check_stop();
        ssize_t n = read(r, data, sizeof data - 1);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0)
            fail("read");
        emit(DEBUG, "read", r, n, 0, "Pipeline output");
        if (!n)
            break;
        data[n] = 0;
        result(data, (size_t)n);
    }
    close_fd(r);
    int rc = 0;
    for (int i = 0; i < stages; i++) {
        int code = reap(pid[i]);
        if (code && !(option == 2 && i == 1 && code == 1))
            rc = 1;
    }
    return rc;
}
