#include "app.h"
#include <string.h>
static GtkWidget *table(GtkListStore **store, GtkWidget **widget, const char **headers, int n) {
    GType types[12];
    for (int i = 0; i < n; i++)
        types[i] = G_TYPE_STRING;
    *store = gtk_list_store_newv(n, types);
    *widget = gtk_tree_view_new_with_model(GTK_TREE_MODEL(*store));
    for (int i = 0; i < n; i++) {
        GtkCellRenderer *r = gtk_cell_renderer_text_new();
        g_object_set(r, "ypad", 7, NULL);
        gtk_tree_view_insert_column_with_attributes(GTK_TREE_VIEW(*widget), -1, headers[i], r,
                                                    "text", i, NULL);
    }
    GtkWidget *s = scroll(*widget);
    gtk_widget_set_size_request(s, 400, 112);
    return s;
}
static Process *selected(void) {
    GtkTreeSelection *sel = gtk_tree_view_get_selection(GTK_TREE_VIEW(app.proc_view));
    GtkTreeIter iter;
    if (!gtk_tree_selection_get_selected(sel, NULL, &iter))
        return NULL;
    GtkTreePath *path = gtk_tree_model_get_path(GTK_TREE_MODEL(app.procs), &iter);
    guint i = gtk_tree_path_get_indices(path)[0];
    gtk_tree_path_free(path);
    return i < app.processes->len ? g_ptr_array_index(app.processes, i) : NULL;
}
static void inspect(void) {
    Process *p = selected();
    if (!p) {
        log_note(WARNING, MONITOR, "Select a process first");
        return;
    }
    char *info = g_strdup_printf(
        "%s   •   PID %d   •   PPID %d\n%s   •   %s\nRead %lld B    Written %lld B\n%s", p->role,
        p->pid, p->ppid, titles[p->page], p->state, (long long)p->read, (long long)p->written,
        p->detail);
    char *valid = g_utf8_make_valid(info, -1);
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(app.window), GTK_DIALOG_DESTROY_WITH_PARENT,
                                          GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE, "%s", valid);
    g_signal_connect_swapped(d, "response", G_CALLBACK(gtk_widget_destroy), d);
    gtk_widget_show(d);
    g_free(info);
    g_free(valid);
}
void refresh_monitor(void) {
    Process *chosen = selected();
    gtk_list_store_clear(app.procs);
    gtk_list_store_clear(app.fds);
    for (guint i = 0; i < app.processes->len; i++) {
        Process *p = g_ptr_array_index(app.processes, i);
        GtkTreeIter iter;
        char pid[16], ppid[16], elapsed[40], status[16] = "—", rx[32], tx[32];
        g_snprintf(pid, sizeof pid, "%d", p->pid);
        g_snprintf(ppid, sizeof ppid, "%d", p->ppid);
        g_snprintf(elapsed, sizeof elapsed, "%.3f s",
                   ((p->end ? p->end : now_us()) - p->start) / 1e6);
        if (p->exit >= 0)
            g_snprintf(status, sizeof status, "%d", p->exit);
        g_snprintf(rx, sizeof rx, "%lld", (long long)p->read);
        g_snprintf(tx, sizeof tx, "%lld", (long long)p->written);
        char *process = p->page == CHAT || p->page == FIFO ? "ipc_fifo_peer"
                        : p->order >= 0                    ? p->role
                                                           : "ipc_worker";
        gtk_list_store_insert_with_values(app.procs, &iter, -1, 0, pid, 1, ppid, 2, process, 3,
                                          p->role, 4, titles[p->page], 5, p->state, 6, p->time, 7,
                                          elapsed, 8, status, 9, rx, 10, tx, -1);
        if (chosen == p)
            gtk_tree_selection_select_iter(
                gtk_tree_view_get_selection(GTK_TREE_VIEW(app.proc_view)), &iter);
        for (int j = 0; j < p->count; j++) {
            Endpoint *f = &p->ends[j];
            char num[16];
            g_snprintf(num, sizeof num, "%d", f->fd);
            gtk_list_store_insert_with_values(
                app.fds, &iter, -1, 0, pid, 1, num, 2, f->name, 3, f->side ? "Write" : "Read", 4,
                f->open ? "Open" : "Closed", 5, f->nonblock ? "Non-blocking" : "Blocking", -1);
        }
    }
}
static void action(GtkButton *b, gpointer data) {
    (void)b;
    switch (GPOINTER_TO_INT(data)) {
    case 1:
        inspect();
        break;
    case 2:
        stop_selected(selected());
        break;
    case 3:
        stop_page(0);
        break;
    case 4:
        gtk_list_store_clear(app.procs);
        for (int i = (int)app.processes->len - 1; i >= 0; i--) {
            Process *p = g_ptr_array_index(app.processes, i);
            if (p->end && !busy(p->page))
                g_ptr_array_remove_index(app.processes, i);
        }
        break;
    }
    refresh_monitor();
}
GtkWidget *monitor_view(void) {
    const char *names[] = {"PID",   "PPID",    "Process", "Role",   "Demo",     "State",
                           "Start", "Elapsed", "Exit",    "Read B", "Written B"};
    const char *fds[] = {"PID", "FD", "Channel", "Endpoint", "State", "Mode"};
    const char *buttons[] = {"Refresh", "Inspect Process", "Stop Selected", "Stop All",
                             "Clear Finished"};
    GtkWidget *root = box(GTK_ORIENTATION_VERTICAL, 10), *row = box(GTK_ORIENTATION_HORIZONTAL, 8);
    for (int i = 0; i < 5; i++)
        pack(row, button(buttons[i], NULL, G_CALLBACK(action), GINT_TO_POINTER(i)), false);
    pack(root, row, false);
    pack(root, table(&app.procs, &app.proc_view, names, 11), true);
    pack(root, label("Tracked pipe endpoints", "section"), false);
    pack(root, table(&app.fds, &app.fd_view, fds, 6), true);
    return root;
}
