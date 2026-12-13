#include "app.h"
#include <errno.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

static int stage, visits;
static bool failed;
static int64_t deadline;
static int old_peer;
#define VERIFY(expr)                                                                               \
    do {                                                                                           \
        if (!(expr)) {                                                                             \
            g_printerr("GUI test: stage %d: %s\n", stage, #expr);                                  \
            failed = true;                                                                         \
            shutdown_app();                                                                        \
            return G_SOURCE_REMOVE;                                                                \
        }                                                                                          \
    } while (0)
static void click(GtkWidget *widget) { gtk_button_clicked(GTK_BUTTON(widget)); }
static int handshakes(int page) {
    int n = 0;
    for (guint i = 0; i < app.processes->len; i++) {
        Process *p = g_ptr_array_index(app.processes, i);
        if (p->page == page && !p->end && p->remote)
            n++;
    }
    return n;
}
static gboolean exercise(gpointer unused) {
    (void)unused;
    VERIFY(now_us() < deadline);
    Lab *one = &app.lab[ONE], *two = &app.lab[TWO];
    switch (stage) {
    case 0:
        click(app.nav[visits]);
        VERIFY(app.page == visits);
        VERIFY(!strcmp(gtk_stack_get_visible_child_name(GTK_STACK(app.stack)), titles[visits]));
        if (++visits < PAGES)
            return G_SOURCE_CONTINUE;
        click(app.nav[ONE]);
        click(one->stage);
        break;
    case 1:
        if (!one->phase)
            return G_SOURCE_CONTINUE;
        VERIFY(one->phase == 1 && !one->bytes);
        click(one->write);
        break;
    case 2:
        if (!one->phase)
            return G_SOURCE_CONTINUE;
        VERIFY(one->phase == 2 && one->bytes && !one->received);
        click(one->read);
        break;
    case 3:
        if (busy(ONE))
            return G_SOURCE_CONTINUE;
        VERIFY(!strcmp(one->text->str, "Hello from Parent"));
        click(app.nav[TWO]);
        gtk_combo_box_set_active(GTK_COMBO_BOX(two->option), 4);
        click(two->go);
        break;
    case 4:
        if (busy(TWO))
            return G_SOURCE_CONTINUE;
        VERIFY(!strcmp(two->text->str, "40"));
        click(app.nav[MULTI]);
        click(app.lab[MULTI].go);
        break;
    case 5:
        if (busy(MULTI))
            return G_SOURCE_CONTINUE;
        VERIFY(!strcmp(app.lab[MULTI].text->str, "36"));
        click(app.nav[SHELL]);
        click(app.lab[SHELL].go);
        break;
    case 6:
        if (busy(SHELL))
            return G_SOURCE_CONTINUE;
        VERIFY(atoi(app.lab[SHELL].text->str) > 0);
        click(app.nav[ERRORS]);
        click(app.lab[ERRORS].go);
        break;
    case 7:
        if (busy(ERRORS))
            return G_SOURCE_CONTINUE;
        VERIFY(strstr(app.lab[ERRORS].text->str, "EAGAIN"));
        VERIFY(app.completed == 5);
        click(app.nav[BLOCK]);
        start_demo(BLOCK, 10000, "cancel");
        break;
    case 8:
        if (active_count() != 2)
            return G_SOURCE_CONTINUE;
        click(app.nav[MONITOR]);
        refresh_monitor();
        VERIFY(gtk_tree_model_iter_n_children(GTK_TREE_MODEL(app.fds), NULL) > 0);
        reset_lab(BLOCK);
        break;
    case 9:
        if (busy(BLOCK))
            return G_SOURCE_CONTINUE;
        VERIFY(app.lab[BLOCK].serial == 0 && active_count() == 0);
        click(app.nav[FIFO]);
        manage_fifo(true);
        VERIFY(app.fifo[0].path[0]);
        start_peer(FIFO, 0);
        start_peer(FIFO, 1);
        break;
    case 10:
        if (!handshakes(FIFO))
            return G_SOURCE_CONTINUE;
        VERIFY(active_count() == 2);
        stop_page(FIFO);
        break;
    case 11:
        if (busy(FIFO))
            return G_SOURCE_CONTINUE;
        manage_fifo(false);
        VERIFY(!app.fifo[0].path[0]);
        click(app.nav[CHAT]);
        start_peer(CHAT, 0);
        start_peer(CHAT, 1);
        break;
    case 12:
        if (handshakes(CHAT) != 2)
            return G_SOURCE_CONTINUE;
        old_peer = app.run[11].pid;
        VERIFY(old_peer && old_peer != app.run[10].pid);
        stop_selected(g_ptr_array_index(app.processes, app.processes->len - 1));
        break;
    case 13:
        if (active_count() != 1 || handshakes(CHAT) != 0)
            return G_SOURCE_CONTINUE;
        start_peer(CHAT, 1);
        break;
    case 14:
        if (handshakes(CHAT) != 2)
            return G_SOURCE_CONTINUE;
        VERIFY(app.run[11].pid != old_peer);
        VERIFY(app.reads && app.writes && app.bytes);
        gtk_entry_set_text(GTK_ENTRY(app.search), "waitpid");
        render_logs();
        VERIFY(gtk_text_buffer_get_char_count(gtk_text_view_get_buffer(GTK_TEXT_VIEW(app.log))) >
               0);
        start_demo(BLOCK, 10000, "stop");
        break;
    case 15:
        if (active_count() < 4)
            return G_SOURCE_CONTINUE;
        stop_selected(g_ptr_array_index(app.processes, app.processes->len - 1));
        break;
    case 16:
        if (busy(BLOCK))
            return G_SOURCE_CONTINUE;
        VERIFY(active_count() == 2);
        start_demo(BLOCK, 10000, "shutdown");
        break;
    case 17:
        if (active_count() < 4)
            return G_SOURCE_CONTINUE;
        stage++;
        shutdown_app();
        return G_SOURCE_REMOVE;
    }
    stage++;
    return G_SOURCE_CONTINUE;
}
int main(int argc, char **argv) {
    alarm(45);
    deadline = now_us() + 35000000;
    g_timeout_add(110, exercise, NULL);
    int rc = studio_main(argc, argv);
    alarm(0);
    if (rc || failed || stage != 18 || access(app.dir, F_OK) == 0 || errno != ENOENT)
        return 1;
    if (waitpid(-1, NULL, WNOHANG) != -1 || errno != ECHILD)
        return 1;
    g_print("PASS GTK • 12 pages, step gates, demos, monitor, FIFO, peer restart, reset, live "
            "shutdown\n");
    return 0;
}
