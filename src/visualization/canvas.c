#include "app.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#define CYAN 0x46cfff
#define VIOLET 0xaf93ff
#define MINT 0x45dfb4
#define AMBER 0xffbb55
#define RED 0xff7888
#define MUTED 0x93a6c3
#define WHITE 0xe4eefa
static void color(cairo_t *c, unsigned rgb, double alpha) {
    cairo_set_source_rgba(c, (rgb >> 16) / 255., ((rgb >> 8) & 255) / 255., (rgb & 255) / 255.,
                          alpha);
}
static void rect(cairo_t *c, double x, double y, double w, double h, double radius, unsigned rgb,
                 double alpha, bool outline) {
    cairo_new_sub_path(c);
    cairo_arc(c, x + w - radius, y + radius, radius, -G_PI_2, 0);
    cairo_arc(c, x + w - radius, y + h - radius, radius, 0, G_PI_2);
    cairo_arc(c, x + radius, y + h - radius, radius, G_PI_2, G_PI);
    cairo_arc(c, x + radius, y + radius, radius, G_PI, 1.5 * G_PI);
    cairo_close_path(c);
    color(c, rgb, alpha);
    if (outline)
        cairo_stroke(c);
    else
        cairo_fill(c);
}
static void text(cairo_t *c, double x, double y, double size, unsigned rgb, bool bold,
                 const char *s) {
    cairo_select_font_face(c, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(c, size);
    cairo_text_extents_t ext;
    cairo_text_extents(c, s, &ext);
    color(c, rgb, 1);
    cairo_move_to(c, x - ext.width / 2 - ext.x_bearing, y - ext.height / 2 - ext.y_bearing);
    cairo_show_text(c, s);
}
static void line(cairo_t *c, double x, double y, double a, double b, unsigned rgb, double alpha) {
    color(c, rgb, alpha);
    cairo_move_to(c, x, y);
    cairo_line_to(c, a, b);
    cairo_stroke(c);
}
static unsigned state(Process *p, unsigned accent) {
    if (!p)
        return accent;
    if (strstr(p->state, "Waiting"))
        return AMBER;
    if (p->exit > 0 || !strcmp(p->state, "Error"))
        return RED;
    return p->end ? MINT : accent;
}
static void node(cairo_t *c, double x, double y, double width, Process *p, const char *name,
                 unsigned accent, bool small) {
    double h = small ? 62 : 126;
    unsigned tint = state(p, accent);
    rect(c, x - width / 2, y - h / 2, width, h, 10, 0x131f31, 1, false);
    rect(c, x - width / 2, y - h / 2, width, h, 10, tint, .56, true);
    if (!small) {
        double t = y - 31;
        rect(c, x - 19, t - 19, 38, 38, 9, accent, .12, false);
        cairo_set_line_width(c, 1.6);
        rect(c, x - 9, t - 9, 18, 18, 3, accent, 1, true);
        rect(c, x - 4, t - 4, 8, 8, 1, accent, 1, true);
        for (int i = -5; i <= 5; i += 5)
            for (int j = -1; j <= 1; j += 2) {
                line(c, x + i, t + j * 9, x + i, t + j * 13, accent, 1);
                line(c, x + j * 9, t + i, x + j * 13, t + i, accent, 1);
            }
        cairo_set_line_width(c, 1);
    }
    char buf[60];
    text(c, x, y + (small ? -16 : 8), small ? 12 : 14, WHITE, true, p ? p->role : name);
    if (p)
        snprintf(buf, sizeof buf, "PID %d", p->pid);
    else
        snprintf(buf, sizeof buf, "%s", name);
    text(c, x, y + (small ? 0 : 30), 11, MUTED, false,
         p                         ? buf
         : !strcmp(name, "Parent") ? "Producer"
         : !strcmp(name, "Child")  ? "Consumer"
                                   : "Pending");
    if (p)
        text(c, x, y + (small ? 17 : 48), 10, tint, false, p->state);
}
static int descriptor(Process *p, int side) {
    if (p)
        for (int i = 0; i < p->count; i++)
            if (p->ends[i].side == side && strcmp(p->ends[i].name, "Control"))
                return p->ends[i].fd;
    return -1;
}
static void path(cairo_t *c, double x, double y, double dest, double dy, unsigned rgb, int64_t when,
                 bool tube) {
    double dx = dest - x, delta = dy - y, d = hypot(dx, delta);
    if (d < 1)
        return;
    double progress =
        (now_us() - when) * gtk_spin_button_get_value(GTK_SPIN_BUTTON(app.speed)) / 1100000.;
    cairo_save(c);
    cairo_translate(c, x, y);
    cairo_rotate(c, atan2(delta, dx));
    if (tube) {
        rect(c, 0, -10, d - 5, 20, 6, rgb, .09, false);
        rect(c, 0, -10, d - 5, 20, 6, rgb, .46, true);
        for (double j = 12; j < d - 12; j += 10)
            line(c, j, -6, j, 6, rgb, .24);
    } else
        line(c, 0, 0, d, 0, rgb, .6);
    line(c, d - 7, -5, d, 0, rgb, 1);
    line(c, d - 7, 5, d, 0, rgb, 1);
    if (when && progress >= 0 && progress < 1) {
        double pos = progress * (d - 12);
        rect(c, pos - 3, -10, 20, 20, 6, rgb, .24, false);
        rect(c, pos, -6, 14, 12, 3, rgb, 1, false);
    }
    cairo_restore(c);
}
static void lane(cairo_t *c, double left, double right, double y, Process *from, Process *to,
                 unsigned rgb, const char *name, bool reverse) {
    double mid = (left + right) / 2;
    path(c, reverse ? right : left, y, reverse ? left : right, y, rgb, from ? from->tx : 0, true);
    char heading[72];
    if (from && from->written)
        snprintf(heading, sizeof heading, "%s  •  %lld B", name, (long long)from->written);
    else
        snprintf(heading, sizeof heading, "%s", name);
    text(c, mid, y - 29, 12, rgb, true, heading);
    char a[30] = "write()", b[30] = "read()";
    int w = descriptor(from, 1), r = descriptor(to, 0);
    if (w >= 0)
        snprintf(a, sizeof a, "W · %d", w);
    if (r >= 0)
        snprintf(b, sizeof b, "R · %d", r);
    text(c, reverse ? right - 28 : left + 28, y + 27, 11,
         from && now_us() - from->tx < 900000 ? WHITE : rgb, false, a);
    text(c, reverse ? left + 28 : right - 28, y + 27, 11,
         to && now_us() - to->rx < 900000 ? WHITE : rgb, false, b);
}
static gboolean draw(GtkWidget *area, cairo_t *c, gpointer data) {
    int id = GPOINTER_TO_INT(data);
    Lab *lab = &app.lab[id];
    double w = gtk_widget_get_allocated_width(area), h = gtk_widget_get_allocated_height(area);
    cairo_set_line_width(c, 1);
    color(c, 0x101a2a, 1);
    cairo_paint(c);
    for (int i = 12; i < w; i += 18)
        for (int j = 12; j < h; j += 18) {
            color(c, 0x94abc8, .15);
            cairo_rectangle(c, i, j, 1.4, 1.4);
            cairo_fill(c);
        }
    Process *parent = NULL, *kids[8] = {0};
    int n = 0;
    for (guint i = 0; i < app.processes->len; i++) {
        Process *p = g_ptr_array_index(app.processes, i);
        if (p->page != id || lab->serial != p->serial)
            continue;
        if (id == CHAT || id == FIFO) {
            if (!strcmp(p->role, "Sender") || !strcmp(p->role, "Chat A"))
                parent = p;
            else
                kids[0] = p;
        } else if (p->pid == p->owner)
            parent = p;
        else if (n < 8)
            kids[n++] = p;
    }
    if (id == ERRORS && n < 2 && gtk_combo_box_get_active(GTK_COMBO_BOX(lab->option)) != 4) {
        Process *probe = kids[0];
        node(c, w * .24, h / 2, 132, probe, "Probe", VIOLET, false);
        lane(c, w * .46, w * .94, h / 2, probe, probe, RED, "Probe pipe", false);
    } else if (id == MULTI) {
        int count = n ? n : gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(lab->spin));
        for (int i = 0; i < count; i++) {
            double x = w / 2 + (w * .5 - 78) * (i % 2 ? 1 : -1),
                   y = h * ((i / 2) + .5) / ((count + 1) / 2);
            char name[16];
            snprintf(name, sizeof name, "Worker %d", i + 1);
            double sign = i % 2 ? 1 : -1;
            Process *k = kids[i];
            path(c, w / 2 + sign * 58, h / 2 - 6, x - sign * 57, y - 5, CYAN, k ? k->rx : 0, false);
            path(c, x - sign * 57, y + 5, w / 2 + sign * 58, h / 2 + 6, VIOLET, k ? k->tx : 0,
                 false);
            node(c, x, y, 114, k, name, VIOLET, true);
        }
        node(c, w / 2, h / 2, 116, parent, "Parent", CYAN, true);
    } else if (id == SHELL) {
        int count = n ? n : gtk_combo_box_get_active(GTK_COMBO_BOX(lab->option)) < 2 ? 2 : 3;
        double width = MIN(128, w / count - 50);
        for (int i = 0; i < count; i++) {
            double x = w * (i + .5) / count;
            node(c, x, h / 2, width, kids[i], "Command", i ? VIOLET : CYAN, false);
            if (i + 1 < count) {
                path(c, x + width / 2, h / 2, x + w / count - width / 2, h / 2, MINT, 0, false);
                char pipe_name[20];
                snprintf(pipe_name, sizeof pipe_name, "Pipe %d", i + 1);
                text(c, x + w / count / 2, h / 2 - 14, 10, MINT, false, pipe_name);
            }
        }
    } else {
        double width = MIN(152, w * .26), left = width / 2 + w * .055, right = w - left;
        bool dual = id == TWO || id == CHAT;
        bool fifo = id == FIFO || id == CHAT;
        if (id == ERRORS && n == 2) {
            parent = kids[0];
            kids[0] = kids[1];
            dual = true;
        }
        node(c, left, h / 2, width, parent, fifo ? "Sender" : "Parent", CYAN, false);
        node(c, right, h / 2, width, kids[0], fifo ? "Receiver" : "Child", VIOLET, false);
        double a = left + width / 2, b = right - width / 2;
        lane(c, a, b, h / 2 - (dual ? 43 : 0), parent, kids[0], CYAN,
             fifo   ? "FIFO A"
             : dual ? "Pipe 1"
                    : "Pipe buffer",
             false);
        if (dual)
            lane(c, a, b, h / 2 + 43, kids[0], parent, VIOLET, fifo ? "FIFO B" : "Pipe 2", true);
    }
    return FALSE;
}
GtkWidget *canvas(int page) {
    GtkWidget *area = gtk_drawing_area_new();
    gtk_widget_set_size_request(area, 410, page == MULTI ? 288 : 184);
    g_signal_connect(area, "draw", G_CALLBACK(draw), GINT_TO_POINTER(page));
    app.lab[page].canvas = area;
    return area;
}
