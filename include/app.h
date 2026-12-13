#ifndef APP_H
#define APP_H
#include "peer.h"
#include <gtk/gtk.h>
enum Page {
    OVERVIEW,
    ONE,
    TWO,
    MULTI,
    FIFO,
    BLOCK,
    SHELL,
    ERRORS,
    CHAT,
    MONITOR,
    SETTINGS,
    ABOUT,
    PAGES
};
typedef struct {
    int fd, side;
    bool open, nonblock;
    char name[64];
} Endpoint;
typedef struct {
    int pid, ppid, remote, page, serial, owner, exit, order;
    int64_t start, end, read, written, rx, tx;
    char role[32], state[40], time[16], detail[500];
    Endpoint ends[44];
    int count;
} Process;
typedef struct {
    int pid, input, output, page, serial;
    int64_t stopping;
    Event event;
    size_t used;
} Run;
typedef struct {
    GtkWidget *entry, *option, *spin, *canvas, *result, *summary, *stage, *write, *read, *step, *go,
        *info;
    int serial, phase, pipes;
    int64_t start, end, bytes, received, response;
    bool result_dirty;
    GString *text;
    char status[80];
} Lab;
typedef struct {
    GtkWidget *window, *stack, *nav[PAGES], *stats[4], *values[4], *status, *live, *log, *level,
        *search, *speed, *pid, *proc_view, *fd_view;
    GtkListStore *procs, *fds;
    Lab lab[PAGES];
    Run run[12];
    GPtrArray *processes;
    GQueue lines;
    int page, serial, completed, errors, reads, writes;
    int64_t bytes, start;
    bool quitting, dirty, logs_dirty;
    Fifo fifo[3];
    char dir[256], os[128];
} App;
extern App app;
int studio_main(int argc, char **argv);
extern const char *titles[PAGES];
GtkWidget *box(GtkOrientation o, int spacing);
GtkWidget *label(const char *s, const char *style);
GtkWidget *button(const char *text, const char *style, GCallback handler, gpointer data);
GtkWidget *scroll(GtkWidget *w);
GtkWidget *tag(GtkWidget *w, const char *style);
void pack(GtkWidget *box, GtkWidget *child, bool expand);
void set_text(GtkWidget *label, const char *fmt, ...) G_GNUC_PRINTF(2, 3);
void navigate(int page);
void start_demo(int page, int option, const char *arg);
void reset_lab(int page);
void step_command(char cmd);
void stop_page(int page);
void stop_selected(Process *p);
bool busy(int page);
int active_count(void);
int pipe_count(void);
void start_peer(int page, int side);
void manage_fifo(bool create);
void shutdown_app(void);
void controller_start(void);
void log_note(int level, int page, const char *msg);
void render_logs(void);
void clear_logs(void);
void update_display(void);
void refresh_monitor(void);
GtkWidget *monitor_view(void);
GtkWidget *canvas(int page);
#endif
