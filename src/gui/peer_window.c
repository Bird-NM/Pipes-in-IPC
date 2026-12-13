#include "peer.h"
#include <errno.h>
#include <glib-unix.h>
#include <gtk/gtk.h>
#include <string.h>
#include <unistd.h>

static Peer peer;
static GtkWidget *name, *input, *send_button, *messages, *status, *notice, *scroll;
static char *pending, *author;
static int64_t started;

static GtkWidget *styled(GtkWidget *w, const char *style) {
    gtk_style_context_add_class(gtk_widget_get_style_context(w), style);
    return w;
}
static void add(GtkWidget *box, GtkWidget *w, bool expand) {
    gtk_box_pack_start(GTK_BOX(box), w, expand, TRUE, 0);
}
static GtkWidget *caption(const char *s, const char *style) {
    GtkWidget *l = gtk_label_new(s);
    gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_label_set_line_wrap(GTK_LABEL(l), TRUE);
    gtk_label_set_line_wrap_mode(GTK_LABEL(l), PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(l), 44);
    return styled(l, style);
}
static void bubble(int pid, const char *sender, const char *body, void *user) {
    (void)user;
    bool self = pid == getpid();
    GDateTime *dt = g_date_time_new_now_local();
    char *time = g_date_time_format(dt, "%H:%M:%S");
    char *meta =
        g_strdup_printf("%s   •   %s   •   PID %d   •   %zu B", sender, time, pid, strlen(body));
    char *valid = g_utf8_make_valid(meta, -1), *content = g_utf8_make_valid(body, -1);
    GtkWidget *v = styled(gtk_box_new(GTK_ORIENTATION_VERTICAL, 5), self ? "outgoing" : "incoming");
    gtk_widget_set_halign(v, self ? GTK_ALIGN_END : GTK_ALIGN_START);
    add(v, caption(valid, "metadata"), false);
    GtkWidget *text = caption(content, "body");
    gtk_label_set_selectable(GTK_LABEL(text), TRUE);
    add(v, text, false);
    add(messages, v, false);
    gtk_widget_show_all(v);
    g_free(content);
    g_free(valid);
    g_free(meta);
    g_free(time);
    g_date_time_unref(dt);
}
static void bottom(GtkWidget *w, GtkAllocation *a, gpointer data) {
    (void)w;
    (void)a;
    (void)data;
    GtkAdjustment *adj = gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll));
    gtk_adjustment_set_value(adj,
                             gtk_adjustment_get_upper(adj) - gtk_adjustment_get_page_size(adj));
}
static gboolean update(gpointer data) {
    (void)data;
    peer_tick(&peer);
    if (pending && !peer.size) {
        if (peer.connected) {
            bubble(getpid(), author, pending, NULL);
            char *s = g_strdup_printf("Written in %.2f ms", (now_us() - started) / 1000.);
            gtk_label_set_text(GTK_LABEL(notice), s);
            g_free(s);
            gtk_entry_set_text(GTK_ENTRY(input), "");
        } else
            gtk_label_set_text(GTK_LABEL(notice), "Peer disconnected • retry after reconnecting");
        g_clear_pointer(&pending, g_free);
        g_clear_pointer(&author, g_free);
    }
    char *state;
    if (!peer.connected)
        state = g_strdup_printf("Offline • %s",
                                peer.error ? g_strerror(peer.error) : "waiting for peer");
    else if (peer.remote)
        state = g_strdup_printf("Online • PID %d", peer.remote);
    else
        state = g_strdup("Reader open");
    gtk_label_set_text(GTK_LABEL(status), state);
    g_free(state);
    gtk_widget_set_sensitive(send_button, peer.connected && !pending);
    gtk_widget_set_sensitive(input, !pending);
    return G_SOURCE_CONTINUE;
}
static void send_message(GtkWidget *w, gpointer data) {
    (void)w;
    (void)data;
    if (pending)
        return;
    const char *sender = gtk_entry_get_text(GTK_ENTRY(name)),
               *text = gtk_entry_get_text(GTK_ENTRY(input));
    if (peer_send(&peer, sender, text)) {
        gtk_label_set_text(GTK_LABEL(notice),
                           errno == EMSGSIZE
                               ? "Enter a name (1–63 bytes) and a message (1–8192 bytes)"
                               : g_strerror(errno));
        return;
    }
    pending = g_strdup(text);
    author = g_strdup(sender);
    started = now_us();
    gtk_widget_grab_focus(input);
}
static gboolean stop(gpointer unused) {
    (void)unused;
    gtk_main_quit();
    return G_SOURCE_REMOVE;
}
static void destroyed(GtkWidget *w, gpointer data) {
    (void)w;
    (void)data;
    gtk_main_quit();
}
int main(int argc, char **argv) {
    if (argc < 4 || (!*argv[2] && !*argv[3])) {
        g_printerr("Usage: ipc_fifo_peer NAME RX_PATH TX_PATH [--events]\n");
        return 2;
    }
    if (argc == 5 && !strcmp(argv[4], "--events")) {
        if (nonblock(1))
            return 1;
        events(1, argv[1]);
    }
    if (peer_init(&peer, argv[2], argv[3], bubble, NULL)) {
        emit(ERROR, "init", -1, -1, errno, "%s", g_strerror(errno));
        g_printerr("%s\n", g_strerror(errno));
        return 1;
    }
    gtk_init(&argc, &argv);
    GtkCssProvider *css = gtk_css_provider_new();
    gtk_css_provider_load_from_path(css, "resources/css/dark.css", NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css),
                                              GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    g_object_unref(css);
    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), argv[1]);
    gtk_window_set_default_size(GTK_WINDOW(win), 492, 580);
    gtk_window_move(GTK_WINDOW(win),
                    (!strcmp(argv[1], "Chat B") || !strcmp(argv[1], "Receiver")) ? 540 : 24, 70);
    g_signal_connect(win, "destroy", G_CALLBACK(destroyed), NULL);
    GtkWidget *root = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(root), 16);
    gtk_container_add(GTK_CONTAINER(win), root);
    GtkWidget *head = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 10);
    char *initial = g_utf8_substring(argv[1], 0, 1);
    add(head, caption(initial, "avatar"), false);
    g_free(initial);
    name = gtk_entry_new();
    gtk_entry_set_text(GTK_ENTRY(name), argv[1]);
    gtk_entry_set_width_chars(GTK_ENTRY(name), 9);
    add(head, name, true);
    add(head, status = caption("Connecting", "cyan"), false);
    add(root, head, false);
    char *info = g_strdup_printf("PID %d     /     %s\nRead    %s\nWrite   %s", getpid(), argv[1],
                                 *argv[2] ? argv[2] : "—", *argv[3] ? argv[3] : "—");
    GtkWidget *technical = caption(info, "metadata");
    gtk_label_set_selectable(GTK_LABEL(technical), TRUE);
    add(root, technical, false);
    g_free(info);
    messages = gtk_box_new(GTK_ORIENTATION_VERTICAL, 10);
    scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(scroll), messages);
    add(root, scroll, true);
    g_signal_connect(messages, "size-allocate", G_CALLBACK(bottom), NULL);
    add(root, notice = caption("", "muted"), false);
    input = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(input), "Write a message…");
    send_button = styled(gtk_button_new_with_label("Send"), "primary");
    GtkWidget *bar = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    add(bar, input, true);
    add(bar, send_button, false);
    add(root, bar, false);
    g_signal_connect(send_button, "clicked", G_CALLBACK(send_message), NULL);
    g_signal_connect(input, "activate", G_CALLBACK(send_message), NULL);
    gtk_widget_show_all(win);
    gtk_widget_set_visible(bar, *argv[3] != 0);
    gtk_widget_grab_focus(input);
    g_unix_signal_add(SIGTERM, stop, NULL);
    g_unix_signal_add(SIGINT, stop, NULL);
    g_timeout_add(50, update, NULL);
    gtk_main();
    peer_close(&peer);
    g_free(author);
    g_free(pending);
    return 0;
}
