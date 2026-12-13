#include "app.h"
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

App app;
static const char *modes[] = {"", "one", "two", "multi", "", "block", "shell", "error"};
static const char *levels[] = {"INFO", "SUCCESS", "WARNING", "ERROR", "DEBUG"};
typedef struct {
    int level, pid;
    char line[750];
} Line;
static void clock_text(char *s, size_t cap) {
    GDateTime *dt = g_date_time_new_now_local();
    char *value = g_date_time_format(dt, "%H:%M:%S");
    g_strlcpy(s, value, cap);
    g_free(value);
    g_date_time_unref(dt);
}
static void log_event(int page, const Event *e) {
    Line *line = g_new0(Line, 1);
    line->level = e->level;
    line->pid = e->pid;
    char stamp[20], fd[20];
    clock_text(stamp, sizeof stamp);
    if (e->fd >= 0)
        g_snprintf(fd, sizeof fd, "fd %d", e->fd);
    else
        strcpy(fd, "—");
    g_snprintf(line->line, sizeof line->line,
               "%s   %-7s   %-12s  %s[%d]  %s  %s  → %lld  %d B  %s%s%s\n", stamp, levels[e->level],
               titles[page], e->role, e->pid, e->call, fd, (long long)e->value, e->bytes, e->text,
               e->err ? "  •  " : "", e->err ? g_strerror(e->err) : "");
    if (e->err) {
        size_t n = strlen(line->line);
        g_snprintf(line->line + n - 1, sizeof line->line - n + 1, " (errno %d)\n", e->err);
    }
    if (e->level == ERROR)
        app.errors++;
    if (app.lines.length >= 2000)
        g_free(g_queue_pop_head(&app.lines));
    g_queue_push_tail(&app.lines, line);
    app.logs_dirty = true;
}
void log_note(int level, int page, const char *msg) {
    Event e = {.pid = getpid(), .ppid = getppid(), .level = level, .fd = -1};
    strcpy(e.role, "Studio");
    strcpy(e.call, "session");
    g_strlcpy(e.text, msg, sizeof e.text);
    log_event(page, &e);
    if (page > 0 && page < MONITOR && level >= WARNING) {
        g_strlcpy(app.lab[page].status, msg, sizeof app.lab[page].status);
        app.dirty = true;
    }
}
void clear_logs(void) {
    g_queue_clear_full(&app.lines, g_free);
    app.logs_dirty = true;
}
void render_logs(void) {
    if (!app.log)
        return;
    int filter = gtk_combo_box_get_active(GTK_COMBO_BOX(app.level));
    const char *search = gtk_entry_get_text(GTK_ENTRY(app.search));
    const char *pid = gtk_entry_get_text(GTK_ENTRY(app.pid));
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(app.log));
    gtk_text_buffer_set_text(buf, "", 0);
    GtkTextIter end;
    gtk_text_buffer_get_end_iter(buf, &end);
    for (GList *l = app.lines.head; l; l = l->next) {
        Line *row = l->data;
        if ((filter == 0 && row->level == DEBUG) || (filter > 1 && row->level != filter - 2) ||
            (*pid && atoi(pid) != row->pid) || !strstr(row->line, search))
            continue;
        char *valid = g_utf8_make_valid(row->line, -1);
        gtk_text_buffer_insert_with_tags_by_name(buf, &end, valid, -1, levels[row->level], NULL);
        g_free(valid);
    }
    gtk_text_buffer_place_cursor(buf, &end);
    gtk_text_view_scroll_mark_onscreen(GTK_TEXT_VIEW(app.log), gtk_text_buffer_get_insert(buf));
    app.logs_dirty = false;
}
static Process *find_proc(Run *run, int pid) {
    for (guint i = app.processes->len; i > 0; i--) {
        Process *p = g_ptr_array_index(app.processes, i - 1);
        if (p->pid == pid && p->serial == run->serial && p->owner == run->pid)
            return p;
    }
    return NULL;
}
static Process *register_proc(Run *r, int pid, int ppid, const char *role, int64_t us) {
    Process *p = find_proc(r, pid);
    if (p)
        return p;
    p = g_new0(Process, 1);
    p->pid = pid;
    p->ppid = ppid;
    p->owner = r->pid;
    p->page = r->page;
    p->serial = r->serial;
    p->start = us;
    p->exit = -1;
    p->order = -1;
    clock_text(p->time, sizeof p->time);
    g_strlcpy(p->role, role, sizeof p->role);
    strcpy(p->state, "Running");
    g_ptr_array_add(app.processes, p);
    return p;
}
static void finish(Process *p, int status, int64_t end) {
    if (!p || p->end)
        return;
    p->end = end;
    p->exit = status;
    strcpy(p->state, status < 0      ? "Disconnected"
                     : status >= 128 ? "Terminated"
                     : status        ? "Error"
                                     : "Completed");
    for (int i = 0; i < p->count; i++)
        p->ends[i].open = false;
}
static void track_fd(Process *p, const Event *e) {
    Endpoint *ep = NULL;
    for (int i = 0; i < p->count; i++)
        if (p->ends[i].fd == e->fd)
            ep = &p->ends[i];
    if (!strcmp(e->call, "endpoint")) {
        if (!ep && p->count < 44)
            ep = &p->ends[p->count++];
        if (ep) {
            *ep = (Endpoint){.fd = e->fd, .side = e->value, .open = true};
            g_strlcpy(ep->name, e->text, sizeof ep->name);
        }
    } else if (ep) {
        if (!strcmp(e->call, "close") && !e->value)
            ep->open = false;
        if (!strcmp(e->call, "nonblock"))
            ep->nonblock = true;
    }
}
static void handle(Run *r, Event *e) {
    int id = r->page;
    Lab *lab = &app.lab[id];
    Process *p = register_proc(r, e->pid, e->ppid, e->role, e->us);
    const char *c = e->call;
    log_event(id, e);
    lab->result_dirty = true;
    if (!strcmp(c, "response"))
        lab->response = e->value;
    if (!strcmp(c, "fork") && e->value > 0)
        register_proc(r, e->value, p->pid, e->text, e->us);
    if (!strcmp(c, "waitpid"))
        finish(find_proc(r, e->value), atoi(e->text), e->us);
    if (!strcmp(c, "pipe") && strncmp(e->text, "Control ", 8))
        lab->pipes++;
    track_fd(p, e);
    if (!strcmp(c, "stage") && lab->phase != -1)
        lab->phase = e->value;
    if (!strcmp(c, "exec"))
        p->order = e->value;
    if (!strcmp(c, "waiting"))
        strcpy(p->state, "Waiting for I/O");
    if (!strcmp(c, "write") && e->value >= 0) {
        p->written += e->bytes;
        app.bytes += e->bytes;
        app.writes++;
        lab->bytes += e->bytes;
        p->tx = now_us();
        strcpy(p->state, "Writing");
    }
    if (!strcmp(c, "read") && e->value >= 0) {
        p->read += e->bytes;
        app.reads++;
        lab->received += e->bytes;
        p->rx = now_us();
        strcpy(p->state, e->value ? "Reading" : "EOF");
    }
    if (!strcmp(c, "input") || !strcmp(c, "exec")) {
        g_strlcpy(p->detail, e->text, sizeof p->detail);
    }
    if (!strcmp(c, "subtotal")) {
        char *s = g_strdup_printf(" → %lld", (long long)e->value);
        g_strlcat(p->detail, s, sizeof p->detail);
        g_free(s);
    }
    if (!strcmp(c, "result"))
        g_string_append(lab->text, e->text);
    if (!strcmp(c, "message") || !strcmp(c, "flushed")) {
        if (!strcmp(c, "message"))
            g_string_append_printf(lab->text, "%s  •  %lld B\n", e->text, (long long)e->value);
        else
            g_string_append_printf(lab->text, "Frame sent  •  %.2f ms\n", e->value / 1000.);
    }
    if (!strcmp(c, "flushed") && p->remote)
        strcpy(p->state, "Connected");
    if (!strcmp(c, "message"))
        strcpy(p->state, "Connected");
    if (!strcmp(c, "poll") && id == BLOCK && e->value > 0)
        strcpy(p->state, "Data available");
    if (id == BLOCK && (!strcmp(c, "write") || !strcmp(c, "waiting") || !strcmp(c, "received") ||
                        !strcmp(c, "poll") || !strcmp(c, "read") || e->err)) {
        g_string_append_printf(lab->text, "%7.2f ms  %s  %s  %s", (e->us - lab->start) / 1000.,
                               e->role, c, e->text);
        if (!strcmp(c, "received"))
            g_string_append_printf(lab->text, " in %.2f ms", e->value / 1000.);
        if (e->err)
            g_string_append_printf(lab->text, " = -1, errno %d", e->err);
        else if (!strcmp(c, "read") || !strcmp(c, "write") || !strcmp(c, "poll"))
            g_string_append_printf(lab->text, " = %lld", (long long)e->value);
        g_string_append_c(lab->text, '\n');
    }
    if (e->level == ERROR || e->err || !strcmp(c, "stage") || !strcmp(c, "waiting") ||
        !strcmp(c, "hello")) {
        g_strlcpy(lab->status, e->text, sizeof lab->status);
        if (e->level == ERROR)
            g_string_append_printf(lab->text, "%s • %s\n", c, e->text);
    }
    if (e->err || e->level == ERROR)
        strcpy(p->state, "Error");
    if (!strcmp(c, "hello")) {
        p->remote = e->value;
        strcpy(p->state, "Connected");
    }
    if (!strcmp(c, "offline"))
        p->remote = 0;
    if (!strcmp(c, "offline"))
        strcpy(p->state, "Offline");
    app.dirty = true;
}
bool busy(int page) {
    for (int i = 0; i < 12; i++)
        if (app.run[i].pid && (!page || app.run[i].page == page))
            return true;
    return false;
}
int active_count(void) {
    int n = 0;
    for (guint i = 0; i < app.processes->len; i++) {
        Process *p = g_ptr_array_index(app.processes, i);
        if (!p->end)
            n++;
    }
    return n;
}
int pipe_count(void) {
    int count = 0;
    for (int i = 1; i < MONITOR; i++)
        if (busy(i))
            count += app.lab[i].pipes;
    for (int i = 0; i < 3; i++)
        if (*app.fifo[i].path)
            count++;
    return count;
}
static void request_stop(Run *r) {
    if (!r->pid || r->stopping)
        return;
    if (kill(r->pid, SIGTERM) < 0 && errno != ESRCH)
        log_note(ERROR, r->page, g_strerror(errno));
    r->stopping = now_us();
}
void stop_page(int page) {
    for (int i = 0; i < 12; i++)
        if (!page || app.run[i].page == page)
            request_stop(&app.run[i]);
}
void stop_selected(Process *p) {
    if (!p || p->end)
        return;
    for (int i = 0; i < 12; i++) {
        Run *r = &app.run[i];
        if (r->pid == p->owner && r->serial == p->serial) {
            if (p->owner == p->pid)
                request_stop(r);
            else {
                pid_t target = p->pid;
                if (write(r->input, &target, sizeof target) != sizeof target ||
                    kill(r->pid, SIGUSR1) < 0)
                    log_note(ERROR, p->page, "Stop request failed");
            }
        }
    }
}
void reset_lab(int page) {
    Lab *lab = &app.lab[page];
    if (busy(page)) {
        stop_page(page);
        lab->phase = -1;
        return;
    }
    lab->serial = lab->phase = lab->pipes = 0;
    lab->start = lab->end = lab->bytes = lab->received = lab->response = 0;
    lab->result_dirty = true;
    g_string_truncate(lab->text, 0);
    strcpy(lab->status, "Ready");
    app.dirty = true;
}
static void spawn(int slot, int page, char **args, const char *role) {
    if (app.quitting || app.run[slot].pid)
        return;
    Lab *lab = &app.lab[page];
    if (!busy(page)) {
        reset_lab(page);
        lab->serial = ++app.serial;
        lab->start = now_us();
        strcpy(lab->status, "Running");
    }
    Run *r = &app.run[slot];
    *r = (Run){.page = page, .serial = lab->serial};
    GError *error = NULL;
    if (!g_spawn_async_with_pipes(NULL, args, NULL, G_SPAWN_DO_NOT_REAP_CHILD, NULL, NULL, &r->pid,
                                  &r->input, &r->output, NULL, &error)) {
        log_note(ERROR, page, error->message);
        g_error_free(error);
        r->pid = 0;
        return;
    }
    if (nonblock(r->output) || nonblock(r->input)) {
        log_note(ERROR, page, "Cannot set non-blocking I/O");
        request_stop(r);
    }
    register_proc(r, r->pid, getpid(), role, now_us());
    app.dirty = true;
}
void start_demo(int page, int option, const char *arg) {
    if (busy(page))
        return;
    if (strlen(arg) > LIMIT) {
        log_note(ERROR, page, "Input exceeds 16384 bytes");
        return;
    }
    char opt[20];
    g_snprintf(opt, sizeof opt, "%d", option);
    char *args[] = {"./bin/ipc_worker", (char *)modes[page], opt, (char *)arg, NULL};
    spawn(page, page, args, "Parent");
}
void step_command(char cmd) {
    Run *r = &app.run[ONE];
    if (!r->pid || write(r->input, &cmd, 1) != 1)
        log_note(ERROR, ONE, "Step unavailable");
    else
        app.lab[ONE].phase = 0;
    app.dirty = true;
}
void manage_fifo(bool create) {
    Fifo *f = &app.fifo[0];
    if (busy(FIFO)) {
        log_note(WARNING, FIFO, "Close both peers first");
        return;
    }
    if (create && *f->path) {
        log_note(WARNING, FIFO, "Delete the current FIFO first");
        return;
    }
    if (!create && !*f->path)
        return;
    const char *name = gtk_entry_get_text(GTK_ENTRY(app.lab[FIFO].entry));
    if (create && (!strcmp(name, "chat_A") || !strcmp(name, "chat_B"))) {
        log_note(WARNING, FIFO, "Name reserved by IPC Chat");
        return;
    }
    int rc = create ? fifo_create(f, app.dir, name) : fifo_delete(f);
    if (rc < 0) {
        int err = errno;
        if (!create && (err == ENOENT || err == ESTALE)) {
            f->path[0] = 0;
            log_note(WARNING, FIFO, "Original FIFO disappeared or changed. Path released.");
        } else
            log_note(ERROR, FIFO, g_strerror(err));
    } else {
        log_note(SUCCESS, FIFO, create ? "mkfifo() succeeded" : "unlink() succeeded");
        strcpy(app.lab[FIFO].status, create ? "FIFO created" : "FIFO deleted");
        app.dirty = true;
    }
}
void start_peer(int page, int side) {
    bool chat = page == CHAT;
    int slot = chat ? 10 + side : 4 + side * 5;
    if (chat) {
        for (int i = 1; i <= 2; i++)
            if (!*app.fifo[i].path &&
                fifo_create(&app.fifo[i], app.dir, i == 1 ? "chat_A" : "chat_B") < 0) {
                log_note(ERROR, CHAT, g_strerror(errno));
                return;
            }
    } else if (!*app.fifo[0].path) {
        log_note(WARNING, FIFO, "Create a FIFO first");
        return;
    }
    char *name = chat ? (side ? "Chat B" : "Chat A") : (side ? "Receiver" : "Sender");
    char *rx = chat ? app.fifo[2 - side].path : side ? app.fifo[0].path : "";
    char *tx = chat ? app.fifo[1 + side].path : side ? "" : app.fifo[0].path;
    char *argv[] = {"./bin/ipc_fifo_peer", name, rx, tx, "--events", NULL};
    spawn(slot, page, argv, name);
}
static void tick_run(Run *r) {
    if (!r->pid)
        return;
    if (r->stopping > 0 && now_us() - r->stopping > 2000000) {
        if (kill(r->pid, SIGKILL) < 0 && errno != ESRCH)
            log_note(ERROR, r->page, g_strerror(errno));
        r->stopping = -1;
    }
    for (int i = 0; i < 256; i++) {
        ssize_t n = read(r->output, (char *)&r->event + r->used, sizeof(Event) - r->used);
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR))
            return;
        if (n <= 0)
            break;
        r->used += n;
        if (r->used == sizeof(Event)) {
            handle(r, &r->event);
            r->used = 0;
        }
        if (i == 255)
            return;
    }
    int status;
    pid_t rc = waitpid(r->pid, &status, WNOHANG);
    if (!rc || (rc < 0 && errno == EINTR))
        return;
    int code = rc < 0 ? -1 : WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    int64_t end = now_us();
    finish(find_proc(r, r->pid), code, end);
    for (guint i = 0; i < app.processes->len; i++) {
        Process *p = g_ptr_array_index(app.processes, i);
        if (p->owner == r->pid && p->serial == r->serial && !p->end)
            finish(p, -1, end);
    }
    Event e = {.pid = getpid(), .level = code ? WARNING : INFO, .value = rc, .fd = -1};
    strcpy(e.role, "Studio");
    strcpy(e.call, "waitpid");
    g_snprintf(e.text, sizeof e.text, "Exit %d", code);
    log_event(r->page, &e);
    close(r->input);
    close(r->output);
    g_spawn_close_pid(r->pid);
    r->pid = 0;
    Lab *lab = &app.lab[r->page];
    if (!busy(r->page)) {
        lab->end = end;
        if (lab->phase == -1)
            reset_lab(r->page);
        else {
            lab->phase = 0;
            if (!code && !r->stopping)
                app.completed++;
            strcpy(lab->status, r->stopping ? "Stopped"
                                : code      ? "Failed • see Event Log"
                                            : "Completed");
        }
    }
    app.dirty = true;
}
void shutdown_app(void) {
    app.quitting = true;
    gtk_widget_set_sensitive(app.window, FALSE);
    stop_page(0);
}
static gboolean tick(gpointer data) {
    (void)data;
    static unsigned frame;
    for (int i = 0; i < 12; i++)
        tick_run(&app.run[i]);
    if (app.quitting && !busy(0)) {
        for (int i = 0; i < 3; i++)
            if (fifo_delete(&app.fifo[i]))
                g_printerr("FIFO retained: %s\n", g_strerror(errno));
        if (rmdir(app.dir))
            g_printerr("Runtime: %s\n", g_strerror(errno));
        gtk_main_quit();
        return G_SOURCE_REMOVE;
    }
    if ((app.dirty && frame % 3 == 0) || frame % 30 == 0) {
        update_display();
        app.dirty = false;
    }
    if (app.logs_dirty && frame % 5 == 0)
        render_logs();
    if (app.page > OVERVIEW && app.page < MONITOR) {
        Lab *lab = &app.lab[app.page];
        if (busy(app.page) || (lab->end && now_us() - lab->end < 4600000))
            gtk_widget_queue_draw(lab->canvas);
    }
    frame++;
    return G_SOURCE_CONTINUE;
}
void controller_start(void) {
    app.processes = g_ptr_array_new_with_free_func(g_free);
    app.start = now_us();
    g_timeout_add(30, tick, NULL);
}
