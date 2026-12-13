#ifndef PEER_H
#define PEER_H
#include "ipc.h"
#include <sys/stat.h>
#define MSG_MAX 8192
typedef struct {
    char path[512];
    struct stat id;
} Fifo;
int fifo_create(Fifo *fifo, const char *dir, const char *name);
int fifo_delete(Fifo *fifo);
typedef void (*Message)(int pid, const char *name, const char *body, void *user);
typedef struct {
    int in, out, remote, error;
    bool hello, connected;
    Fifo rx, tx;
    unsigned char input[MSG_MAX + 80], output[MSG_MAX + 80];
    size_t used, sent, size;
    int64_t started;
    Message message;
    void *user;
} Peer;
int peer_init(Peer *p, const char *rx, const char *tx, Message message, void *user);
void peer_tick(Peer *p);
int peer_send(Peer *p, const char *name, const char *body);
void peer_close(Peer *p);
#endif
