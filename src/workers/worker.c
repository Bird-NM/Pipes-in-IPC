#include "ipc.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
int main(int argc, char **argv) {
    if (argc != 4)
        return 2;
    events(1, "Parent");
    manager_init();
    char *end;
    errno = 0;
    long option = strtol(argv[2], &end, 10);
    if (errno || end == argv[2] || *end || option < -10001 || option > 10000 ||
        strlen(argv[3]) > LIMIT) {
        errno = EINVAL;
        fail("input");
    }
    const char *mode = argv[1];
    emit(INFO, "start", -1, 0, 0, "%s", mode);
    int rc;
    if (!strcmp(mode, "shell"))
        rc = pipeline(option, argv[3]);
    else if (!strcmp(mode, "error"))
        rc = experiment(option);
    else
        rc = anonymous(mode, option, argv[3]);
    cleanup();
    emit(rc ? ERROR : SUCCESS, "finish", -1, rc, 0, rc ? "Experiment failed" : "Completed");
    return rc;
}
