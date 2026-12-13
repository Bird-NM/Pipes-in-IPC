#include "app.h"
#include <errno.h>
#include <glib-unix.h>
#include <stdio.h>
#include <string.h>
#include <sys/utsname.h>
#include <unistd.h>

const char *titles[PAGES] = {"Overview",        "One-way Pipe",      "Two-way Pipe",
                             "Multi-process",   "Named Pipe / FIFO", "Blocking I/O",
                             "Shell Pipeline",  "Error Laboratory",  "IPC Chat",
                             "Process Monitor", "Settings",          "About"};
static const char *icons[PAGES] = {"view-grid-symbolic",
                                   "go-next-symbolic",
                                   "object-flip-horizontal-symbolic",
                                   "network-workgroup-symbolic",
                                   "folder-symbolic",
                                   "alarm-symbolic",
                                   "utilities-terminal-symbolic",
                                   "dialog-warning-symbolic",
                                   "mail-unread-symbolic",
                                   "video-display-symbolic",
                                   "preferences-system-symbolic",
                                   "help-about-symbolic"};
static const char *errors[] = {
    "Empty pipe   •   Keep a writer open. Use poll() before retrying read().",
    "Full pipe   •   A slow reader creates backpressure. Wait for writable space.",
    "EOF   •   Drain pending data after the last writer closes. Stop on read() = 0.",
    "Broken pipe   •   All readers closed. Handle SIGPIPE and stop writing on EPIPE.",
    "Deadlock   •   Both sides read first. Send first on one side or multiplex I/O.",
    "Invalid descriptor   •   A closed FD is stale. Track ownership and close once."};
GtkWidget *tag(GtkWidget *w, const char *style) {
    if (style)
        gtk_style_context_add_class(gtk_widget_get_style_context(w), style);
    return w;
}
GtkWidget *box(GtkOrientation o, int spacing) { return gtk_box_new(o, spacing); }
static GtkWidget *row(int space) { return box(GTK_ORIENTATION_HORIZONTAL, space); }
static GtkWidget *col(int space) { return box(GTK_ORIENTATION_VERTICAL, space); }
void pack(GtkWidget *b, GtkWidget *w, bool expand) {
    gtk_box_pack_start(GTK_BOX(b), w, expand, TRUE, 0);
}
GtkWidget *label(const char *s, const char *style) {
    GtkWidget *l = gtk_label_new(s);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    return tag(l, style);
}
static GtkWidget *wrap(const char *s, const char *style) {
    GtkWidget *l = label(s, style);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 18);
    gtk_label_set_selectable(GTK_LABEL(l), TRUE);
    return l;
}
void set_text(GtkWidget *l, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    char *s = g_strdup_vprintf(fmt, ap);
    va_end(ap);
    char *valid = g_utf8_make_valid(s, -1);
    gtk_label_set_text(GTK_LABEL(l), valid);
    g_free(valid);
    g_free(s);
}
GtkWidget *button(const char *s, const char *style, GCallback fn, gpointer data) {
    GtkWidget *b = gtk_button_new_with_label(s);
    g_signal_connect(b, "clicked", fn, data);
    return tag(b, style);
}
GtkWidget *scroll(GtkWidget *w) {
    GtkWidget *s = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(s), w);
    return s;
}
static GtkWidget *combo(const char *items) {
    GtkWidget *w = gtk_combo_box_text_new();
    char **list = g_strsplit(items, ";", -1);
    for (int i = 0; list[i]; i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(w), list[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(w), 0);
    g_strfreev(list);
    return w;
}
static GtkWidget *entry(const char *text, int width) {
    GtkWidget *w = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(w), text);
    gtk_entry_set_width_chars(GTK_ENTRY(w), width);
    return w;
}
static GtkWidget *icon(const char *name, int size) {
    GtkWidget *w = gtk_image_new_from_icon_name(name, GTK_ICON_SIZE_BUTTON);
    gtk_image_set_pixel_size(GTK_IMAGE(w), size);
    return w;
}
static GtkWidget *text_view(void) {
    GtkWidget *w = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(w), FALSE);
    gtk_text_view_set_cursor_visible(GTK_TEXT_VIEW(w), FALSE);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(w), TRUE);
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(w), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(w), 12);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(w), 12);
    gtk_text_view_set_top_margin(GTK_TEXT_VIEW(w), 8);
    gtk_text_view_set_bottom_margin(GTK_TEXT_VIEW(w), 8);
    gtk_text_view_set_pixels_below_lines(GTK_TEXT_VIEW(w), 4);
    return w;
}
void navigate(int page) {
    if (app.page >= 0)
        gtk_style_context_remove_class(gtk_widget_get_style_context(app.nav[app.page]), "selected");
    app.page = page;
    tag(app.nav[page], "selected");
    gtk_stack_set_visible_child_name(GTK_STACK(app.stack), titles[page]);
    app.dirty = true;
}
static void nav(GtkWidget *b, gpointer data) {
    (void)b;
    navigate(GPOINTER_TO_INT(data));
}
static GtkWidget *nav_button(int i, bool quick) {
    GtkWidget *b = tag(gtk_button_new(), quick ? "quick" : "nav");
    GtkWidget *r = row(11);
    pack(r, icon(icons[i], 17), false);
    pack(r, label(titles[i], NULL), true);
    if (quick)
        pack(r, icon("go-next-symbolic", 14), false);
    gtk_container_add(GTK_CONTAINER(b), r);
    g_signal_connect(b, "clicked", G_CALLBACK(nav), GINT_TO_POINTER(i));
    return b;
}
static void reset_stats(GtkWidget *b, gpointer data) {
    (void)b;
    (void)data;
    app.bytes = app.completed = app.errors = app.reads = app.writes = 0;
    log_note(INFO, 0, "Session counters reset");
    app.dirty = true;
}
static GtkWidget *overview(void) {
    GtkWidget *v = col(16), *metrics = row(12);
    const char *names[] = {"Active processes", "Managed pipes", "Bytes written", "Completed runs"};
    const char *symbols[] = {"video-display-symbolic", "object-flip-horizontal-symbolic",
                             "go-up-symbolic", "object-select-symbolic"};
    const char *colors[] = {"cyan", "violet", "amber", "mint"};
    for (int i = 0; i < 4; i++) {
        GtkWidget *card = tag(col(7), "card"), *r = row(6);
        pack(r, label(names[i], "muted"), true);
        pack(r, tag(icon(symbols[i], 18), colors[i]), false);
        pack(card, r, false);
        app.stats[i] = label("0", "metric");
        pack(card, app.stats[i], false);
        pack(metrics, card, true);
    }
    gtk_box_set_homogeneous(GTK_BOX(metrics), TRUE);
    pack(v, metrics, false);
    GtkWidget *body = row(14), *flow = tag(col(0), "flow-card"), *aside = tag(col(5), "card");
    GtkWidget *heading = tag(row(6), "inset");
    pack(heading, label("Pipe architecture", "section"), true);
    pack(heading, label("ONE-WAY", "eyebrow"), false);
    pack(flow, heading, false);
    pack(flow, canvas(0), true);
    pack(body, flow, true);
    gtk_widget_set_size_request(aside, 212, -1);
    pack(aside, label("Quick launch", "section"), false);
    int ids[] = {ONE, TWO, MULTI, SHELL, CHAT};
    for (int i = 0; i < 5; i++)
        pack(aside, nav_button(ids[i], true), true);
    pack(body, aside, false);
    pack(v, body, true);
    GtkWidget *stats = tag(row(12), "card");
    const char *labels[] = {"Uptime", "Read calls", "Write calls", "Error events"};
    for (int i = 0; i < 4; i++) {
        GtkWidget *b = col(4);
        pack(b, label(labels[i], "muted"), false);
        app.values[i] = label("", "number");
        pack(b, app.values[i], false);
        pack(stats, b, true);
    }
    pack(v, stats, false);
    return v;
}
static void option_changed(GtkWidget *w, gpointer data) {
    int page = GPOINTER_TO_INT(data), idx = gtk_combo_box_get_active(GTK_COMBO_BOX(w));
    Lab *l = &app.lab[page];
    if (page == ERRORS)
        set_text(l->info, "%s", errors[idx]);
    if (page == SHELL) {
        const char *args[] = {".", ".", "pipe", "pear\\napple\\npear\\n"};
        const char *hints[] = {"Directory path", "Directory path",
                               "Literal pattern in the sample lines",
                               "Input lines • use \\n for line breaks"};
        gtk_entry_set_text(GTK_ENTRY(l->entry), args[idx]);
        set_text(l->info, "%s", hints[idx]);
    }
    if (page == TWO)
        gtk_entry_set_text(GTK_ENTRY(l->entry), idx == 4 ? "15 25" : "Hello, pipes!");
}
static void run_action(GtkWidget *w, gpointer data) {
    (void)w;
    int page = app.page;
    Lab *l = &app.lab[page];
    int action = GPOINTER_TO_INT(data);
    if (action == 1) {
        stop_page(page);
        return;
    }
    if (action == 2) {
        reset_lab(page);
        return;
    }
    if (action == 3 || action == 4) {
        step_command(action == 3 ? 'W' : 'R');
        return;
    }
    if (page == FIFO || page == CHAT) {
        if (action == 5 || action == 6)
            manage_fifo(action == 5);
        else if (action == 9) {
            start_peer(page, 0);
            start_peer(page, 1);
        } else
            start_peer(page, action == 8);
        return;
    }
    int option = l->option ? gtk_combo_box_get_active(GTK_COMBO_BOX(l->option)) : 0;
    if (page == MULTI)
        option = gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(l->spin));
    if (page == BLOCK) {
        int delay = (int)(gtk_spin_button_get_value(GTK_SPIN_BUTTON(l->spin)) * 1000 + .5);
        option = option ? -delay - 1 : delay;
    }
    if (page == ONE) {
        if (action == 10 && busy(ONE)) {
            if (l->phase > 0)
                step_command(l->phase == 1 ? 'W' : 'R');
            return;
        }
        option = action == 10 || action == 11;
    }
    const char *s = l->entry ? gtk_entry_get_text(GTK_ENTRY(l->entry)) : "";
    char **parts = NULL;
    char *lines = NULL;
    if (page == SHELL && option == 3) {
        parts = g_strsplit(s, "\\n", -1);
        lines = g_strjoinv("\n", parts);
    }
    start_demo(page, option, lines ? lines : s);
    g_free(lines);
    g_strfreev(parts);
}
static GtkWidget *control(const char *s, int id, bool primary) {
    return button(s, primary ? "primary" : NULL, G_CALLBACK(run_action), GINT_TO_POINTER(id));
}
static GtkWidget *lab_view(int page) {
    Lab *l = &app.lab[page];
    GtkWidget *body = row(12), *v = col(10), *bar = row(8), *actions = row(6),
              *right = tag(col(8), "card");
    const char *input[] = {
        "",  "Hello from Parent", "Hello, pipes!", "1 2 3 4 5 6 7 8", "channel", "Ready", ".", NULL,
        NULL};
    const char *options[] = {
        "",
        "",
        "Echo;Uppercase (ASCII);Reverse;Count bytes;Add integers",
        "",
        "",
        "Blocking;Non-blocking",
        "ls -l | wc -l;ls | sort;printf | grep | wc;cat | sort | uniq",
        "Empty pipe;Full pipe;End of file;Broken pipe;Deadlock;Invalid descriptor",
        ""};
    l->info = wrap("", "muted");
    if (*options[page]) {
        l->option = combo(options[page]);
        pack(bar, l->option, false);
        g_signal_connect(l->option, "changed", G_CALLBACK(option_changed), GINT_TO_POINTER(page));
    }
    if (page == MULTI || page == BLOCK) {
        pack(bar, label(page == MULTI ? "Workers" : "Delay (s)", "muted"), false);
        l->spin = gtk_spin_button_new_with_range(page == MULTI ? 2 : 0, page == MULTI ? 8 : 10,
                                                 page == MULTI ? 1 : .1);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(l->spin), page == MULTI ? 4 : 2);
        pack(bar, l->spin, false);
    }
    if (input[page]) {
        l->entry = entry(input[page], 10);
        pack(bar, l->entry, true);
    }
    if (page == ERRORS || page == SHELL)
        option_changed(l->option, GINT_TO_POINTER(page));
    if (page == CHAT || page == FIFO) {
        if (page == FIFO) {
            pack(bar, control("Create FIFO", 5, true), false);
            pack(bar, control("Delete", 6, false), false);
        } else
            pack(bar, control("Open both chats", 9, true), false);
        pack(actions, control(page == FIFO ? "Open Sender" : "Open Chat A", 7, false), false);
        pack(actions, control(page == FIFO ? "Open Receiver" : "Open Chat B", 8, false), false);
    } else {
        l->go = control(page == ONE      ? "Run Automatically"
                        : page == ERRORS ? "Run Experiment"
                                         : "Run Demo",
                        0, true);
        pack(bar, l->go, false);
    }
    if (page == ONE) {
        pack(actions, l->stage = control("Create", 11, false), false);
        pack(actions, l->write = control("Write", 3, false), false);
        pack(actions, l->read = control("Read", 4, false), false);
        pack(actions, l->step = control("Step by Step", 10, false), false);
    }
    pack(actions,
         control(page == ONE    ? "Close Pipe"
                 : page == FIFO ? "Close FIFO"
                                : "Stop",
                 1, false),
         false);
    pack(actions, control("Reset", 2, false), false);
    pack(v, bar, false);
    if (page == ERRORS || page == SHELL || page == CHAT || page == FIFO)
        pack(v, l->info, false);
    else
        gtk_widget_destroy(l->info);
    pack(v, actions, false);
    pack(v, canvas(page), true);
    l->result = text_view();
    GtkWidget *results = scroll(l->result);
    gtk_widget_set_size_request(results, 310, 74);
    pack(v, results, true);
    pack(body, v, true);
    gtk_widget_set_size_request(right, 228, -1);
    pack(right, label("Inspector", "section"), false);
    l->summary = wrap("", "inspector");
    gtk_label_set_yalign(GTK_LABEL(l->summary), 0);
    pack(right, scroll(l->summary), true);
    pack(body, right, false);
    return body;
}
static GtkWidget *page_view(int page) {
    GtkWidget *root = tag(col(14), "workspace"), *heading = row(8);
    pack(heading, label(titles[page], "title"), true);
    if (page == OVERVIEW)
        pack(heading, button("Reset Statistics", NULL, G_CALLBACK(reset_stats), NULL), false);
    if (page > 0 && page < MONITOR)
        pack(heading, label("SESSION INSPECTOR", "eyebrow"), false);
    pack(root, heading, false);
    if (page == OVERVIEW)
        pack(root, overview(), true);
    else if (page < MONITOR)
        pack(root, lab_view(page), true);
    else if (page == MONITOR)
        pack(root, monitor_view(), true);
    else if (page == SETTINGS) {
        GtkWidget *r = tag(row(12), "card");
        pack(r, label("Animation speed  ×", "section"), true);
        app.speed = gtk_spin_button_new_with_range(.25, 3, .25);
        gtk_spin_button_set_value(GTK_SPIN_BUTTON(app.speed), 1);
        pack(r, app.speed, false);
        pack(root, r, false);
        pack(root,
             label("Playback speed affects packet motion only. Timings use the monotonic clock.",
                   "muted"),
             false);
    } else {
        pack(root, label("IPC Pipes Studio    /    1.0", "section"), false);
        pack(root, label("IPC Visual Laboratory    •    C11, POSIX, GTK 3 and Cairo", "muted"),
             false);
        pack(root,
             label("Metrics cover managed processes and instrumented data channels only.", "muted"),
             false);
        pack(root,
             label(
                 "Pipe graphics illustrate direction. Application states describe observed events.",
                 "muted"),
             false);
    }
    GtkWidget *s = scroll(root);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(s), GTK_POLICY_AUTOMATIC,
                                   GTK_POLICY_AUTOMATIC);
    return s;
}
static void update_lab(int id) {
    Lab *l = &app.lab[id];
    bool active = busy(id);
    gtk_widget_queue_draw(l->canvas);
    if (l->go)
        gtk_widget_set_sensitive(l->go, !active);
    if (id == ONE) {
        gtk_widget_set_sensitive(l->write, l->phase == 1);
        gtk_widget_set_sensitive(l->read, l->phase == 2);
        gtk_widget_set_sensitive(l->stage, !active);
        gtk_widget_set_sensitive(l->step, !active || l->phase > 0);
    }
    if (l->entry)
        gtk_widget_set_sensitive(l->entry, !active);
    if (l->option)
        gtk_widget_set_sensitive(l->option, !active);
    if (l->spin)
        gtk_widget_set_sensitive(l->spin, !active);
    if (id == FIFO)
        set_text(l->info, "%s%s", app.dir,
                 *app.fifo[0].path ? strrchr(app.fifo[0].path, '/')
                                   : "/  •  Choose a name with letters, digits, - or _");
    if (id == CHAT)
        set_text(l->info, "%s/chat_A   ⇄   chat_B", app.dir);
    GString *s = g_string_new(l->status);
    int64_t elapsed = l->start ? (l->end ? l->end : now_us()) - l->start : 0;
    g_string_append_printf(s, "\n%.2f ms\n%lld B sent  /  %lld B read\n", elapsed / 1000.,
                           (long long)l->bytes, (long long)l->received);
    if (l->response)
        g_string_append_printf(s, "Response %.3f ms\n", l->response / 1000.);
    if (id == MULTI) {
        int running = 0;
        for (guint i = 0; i < app.processes->len; i++) {
            Process *p = g_ptr_array_index(app.processes, i);
            if (p->serial == l->serial && !p->end && p->owner != p->pid)
                running++;
        }
        g_string_append_printf(s, "%d active workers\n", running);
    }
    for (guint i = 0; i < app.processes->len; i++) {
        Process *p = g_ptr_array_index(app.processes, i);
        if (p->serial != l->serial || p->page != id)
            continue;
        g_string_append_printf(s, "\n%s  •  %s\nPID %d   PPID %d\n", p->role, p->state, p->pid,
                               p->ppid);
        for (int j = 0; j < p->count; j++) {
            Endpoint *f = &p->ends[j];
            if (!strcmp(f->name, "Control"))
                continue;
            g_string_append_printf(s, "%s  %c%d  %s\n", f->name, f->side ? 'W' : 'R', f->fd,
                                   f->open ? "open" : "closed");
        }
        if (p->detail[0])
            g_string_append_printf(s, "%s\n", p->detail);
        if (p->exit >= 0)
            g_string_append_printf(s, "Exit %d  •  %.2f ms\n", p->exit,
                                   (p->end - p->start) / 1000.);
    }
    set_text(l->summary, "%s", s->str);
    g_string_free(s, TRUE);
    if (!l->result_dirty)
        return;
    l->result_dirty = false;
    char *valid = g_utf8_make_valid(l->text->str, -1);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(l->result)), valid, -1);
    g_free(valid);
}
void update_display(void) {
    int64_t seconds = (now_us() - app.start) / 1000000;
    int active = active_count(), pipes = pipe_count();
    set_text(app.stats[0], "%d", active);
    set_text(app.stats[1], "%d", pipes);
    set_text(app.stats[2], "%lld", (long long)app.bytes);
    set_text(app.stats[3], "%d", app.completed);
    set_text(app.values[0], "%02d:%02d:%02d", (int)(seconds / 3600), (int)(seconds / 60 % 60),
             (int)(seconds % 60));
    set_text(app.values[1], "%d", app.reads);
    set_text(app.values[2], "%d", app.writes);
    set_text(app.values[3], "%d", app.errors);
    set_text(app.live, active ? "●  Running" : "●  Ready");
    set_text(app.status,
             "Studio PID %d      /      %d active processes      /      %d pipes      /      %lld "
             "B written",
             getpid(), active, pipes, (long long)app.bytes);
    if (app.page > 0 && app.page < MONITOR)
        update_lab(app.page);
    if (app.page == MONITOR)
        refresh_monitor();
}
static void filter_change(GtkWidget *w, gpointer data) {
    (void)w;
    (void)data;
    app.logs_dirty = true;
}
static void log_action(GtkWidget *b, gpointer data) {
    (void)b;
    int action = GPOINTER_TO_INT(data);
    if (!action) {
        clear_logs();
        return;
    }
    render_logs();
    GtkTextBuffer *buf = gtk_text_view_get_buffer(GTK_TEXT_VIEW(app.log));
    GtkTextIter start, end;
    gtk_text_buffer_get_bounds(buf, &start, &end);
    char *s = gtk_text_buffer_get_text(buf, &start, &end, FALSE);
    if (action == 1)
        gtk_clipboard_set_text(gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), s, -1);
    else {
        GtkWidget *d = gtk_file_chooser_dialog_new(
            "Export Event Log", GTK_WINDOW(app.window), GTK_FILE_CHOOSER_ACTION_SAVE, "Cancel",
            GTK_RESPONSE_CANCEL, "Save", GTK_RESPONSE_ACCEPT, NULL);
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "ipc-events.txt");
        gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
        if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
            char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
            GError *err = NULL;
            if (!g_file_set_contents(path, s, -1, &err)) {
                log_note(ERROR, 0, err->message);
                g_error_free(err);
            }
            g_free(path);
        }
        gtk_widget_destroy(d);
    }
    g_free(s);
}
static GtkWidget *log_view(void) {
    GtkWidget *v = tag(col(0), "log"), *bar = tag(row(8), "toolbar");
    pack(bar, tag(icon("utilities-terminal-symbolic", 17), "cyan"), false);
    pack(bar, label("Event Log", "section"), true);
    app.level = combo("Activity;All levels;INFO;SUCCESS;WARNING;ERROR;DEBUG");
    app.pid = entry("", 5);
    app.search = entry("", 12);
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.pid), "PID");
    gtk_entry_set_placeholder_text(GTK_ENTRY(app.search), "Search events");
    GtkWidget *fields[] = {app.level, app.pid, app.search};
    for (int i = 0; i < 3; i++) {
        pack(bar, fields[i], false);
        g_signal_connect(fields[i], "changed", G_CALLBACK(filter_change), NULL);
    }
    const char *names[] = {"Clear", "Copy", "Export TXT"};
    for (int i = 0; i < 3; i++)
        pack(bar, button(names[i], "quiet", G_CALLBACK(log_action), GINT_TO_POINTER(i)), false);
    pack(v, bar, false);
    app.log = text_view();
    const char *levels[] = {"INFO", "SUCCESS", "WARNING", "ERROR", "DEBUG"};
    const char *colors[] = {"#a5bbd2", "#51dcb2", "#f5bc63", "#ff8191", "#859cb9"};
    for (int i = 0; i < 5; i++)
        gtk_text_buffer_create_tag(gtk_text_view_get_buffer(GTK_TEXT_VIEW(app.log)), levels[i],
                                   "foreground", colors[i], NULL);
    pack(v, scroll(app.log), true);
    return v;
}
static gboolean close_window(GtkWidget *w, GdkEvent *e, gpointer data) {
    (void)w;
    (void)e;
    (void)data;
    shutdown_app();
    return TRUE;
}
static gboolean terminate(gpointer data) {
    (void)data;
    shutdown_app();
    return G_SOURCE_REMOVE;
}
int studio_main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    if (set_signal(SIGPIPE, SIG_IGN))
        return 1;
    struct utsname os;
    if (uname(&os))
        return 1;
    g_snprintf(app.os, sizeof app.os, "%s %s  •  %s", os.sysname, os.release, os.machine);
    strcpy(app.dir, "/tmp/ipc-studio-XXXXXX");
    if (!mkdtemp(app.dir)) {
        perror("mkdtemp");
        return 1;
    }
    app.page = -1;
    controller_start();
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_path(css, "resources/css/dark.css", NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    app.window = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(app.window), "IPC Pipes Studio");
    gtk_window_set_default_size(GTK_WINDOW(app.window), 1280, 800);
    g_signal_connect(app.window, "delete-event", G_CALLBACK(close_window), NULL);
    g_unix_signal_add(SIGTERM, terminate, NULL);
    g_unix_signal_add(SIGINT, terminate, NULL);
    GtkWidget *root = col(0), *top = tag(row(12), "top"), *body = row(0),
              *sidebar = tag(col(3), "sidebar");
    gtk_container_add(GTK_CONTAINER(app.window), root);
    pack(top, tag(icon("object-flip-horizontal-symbolic", 22), "logo"), false);
    pack(top, label("IPC Pipes Studio", "brand"), false);
    pack(top, label(" /   IPC Visual Laboratory", "muted"), true);
    pack(top, label(app.os, "muted"), false);
    pack(top, app.live = label("", "live"), false);
    pack(root, top, false);
    pack(root, body, true);
    gtk_widget_set_size_request(sidebar, 208, -1);
    pack(body, sidebar, false);
    app.stack = gtk_stack_new();
    gtk_stack_set_transition_type(GTK_STACK(app.stack), GTK_STACK_TRANSITION_TYPE_CROSSFADE);
    gtk_stack_set_transition_duration(GTK_STACK(app.stack), 120);
    for (int i = 0; i < PAGES; i++) {
        if (i == 0 || i == 1 || i == MONITOR)
            pack(sidebar,
                 label(i == 0   ? "WORKSPACE"
                       : i == 1 ? "EXPERIMENTS"
                                : "SYSTEM",
                       "group"),
                 false);
        app.nav[i] = nav_button(i, false);
        pack(sidebar, app.nav[i], false);
        if (i > 0 && i < MONITOR) {
            app.lab[i].text = g_string_new("");
            reset_lab(i);
        }
        gtk_stack_add_named(GTK_STACK(app.stack), page_view(i), titles[i]);
    }
    GtkWidget *paned = gtk_paned_new(GTK_ORIENTATION_VERTICAL);
    gtk_paned_pack1(GTK_PANED(paned), app.stack, TRUE, FALSE);
    gtk_paned_pack2(GTK_PANED(paned), log_view(), FALSE, FALSE);
    gtk_paned_set_position(GTK_PANED(paned), 514);
    pack(body, paned, true);
    GtkWidget *foot = tag(row(12), "foot");
    pack(foot, app.status = label("", "muted"), true);
    pack(foot, label("Application session", "cyan"), false);
    pack(root, foot, false);
    navigate(OVERVIEW);
    log_note(INFO, 0, "Studio started • event capture enabled");
    update_display();
    gtk_widget_show_all(app.window);
    gtk_main();
    gtk_widget_destroy(app.window);
    for (int i = 1; i < MONITOR; i++)
        g_string_free(app.lab[i].text, TRUE);
    clear_logs();
    g_ptr_array_free(app.processes, TRUE);
    g_object_unref(app.procs);
    g_object_unref(app.fds);
    return 0;
}
