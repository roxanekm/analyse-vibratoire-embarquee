#include <cstdio>
#include <cstring>
#ifndef HEADLESS
#include <cairo.h>
#ifndef PREVIEW
#include <gtk/gtk.h>
#include "presentation.hpp"
#endif
#else
#include <chrono>
static auto g_get_monotonic_time() {
    return std::chrono::duration_cast<std::chrono::microseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}
#endif
#include "packet.hpp"
#include <unistd.h>
#include <sys/socket.h>
#include <cerrno>
static Packet frames[75];
int received = 0, selected = -1;
bool failed = false, finished = false, paused = false, waiting = true, missing = false;
bool outstanding = false, discard = false, ack = false, painted = false;
int64_t nextRequest = 0, lastValid = 0;
unsigned ackKind = 'H';
size_t part = 0;
int inCycle() {
    return received ? (received - 1) % 75 + 1 : 0;
}
int current() {
    return selected >= 0 ? selected : inCycle() - 1;
}
Packet &packet() {
    return frames[current()];
}
int streak() {
    int n = current(), j = n;
    while (j % 15 && frames[j - 1].label == frames[n].label)
        --j;
    return n - j + 1;
}
using S = const char *;
constexpr int ink = 0x202d36, grey = 0x42535e, line = 0xbbc5ca, blue = 0x005a93, green = 0x126443,
              red = 0xaf1521, white = 0xffffff;
S states[] = {"Désalignement horizontal", "Balourd", "Normal", "Défaut de roulement",
              "Désalignement vertical"};
S axes[] = {"A1", "R1", "T1", "A2", "R2", "T2"};
S tabs[] = {"Supervision", "Vibrations", "Analyse", "Historique", "Maintenance"};
struct State {
    int tab = 0, axis = 0, mode = 0;
} ui;
int peak() {
    int a = 0;
    for (int k = 1; k < 6; k++)
        if (packet().values[k][0] > packet().values[a][0])
            a = k;
    return a;
}
struct Area {
    int x, y, w, h, action;
};
Area areas[24];
int count;
void hit(int x, int y, int w, int h, int action) {
    areas[count++] = {x, y, w, h, action};
}
int actionAt(double x, double y) {
    for (int i = 0; i < count; i++) {
        auto a = areas[i];
        if (x >= a.x && x < a.x + a.w && y >= a.y && y < a.y + a.h)
            return a.action;
    }
    return -1;
}
void activate(int a) {
    if (a < 0)
        return;
    if (a == 50) {
        selected = -1;
        ui.tab = 0;
        return;
    }
    if (a < 5)
        ui.tab = a;
    else if (a == 40 || a == 41) {
        ui.axis = 1;
        ui.tab = a == 40 ? 1 : 2;
        ui.mode = 1;
    } else if (a >= 100) {
        selected = a - 100;
        ui.axis = peak();
        ui.tab = 0;
        ui.mode = 0;
    } else if (a >= 20)
        ui.mode = a - 20;
    else
        ui.axis = a - 10;
}
#ifndef HEADLESS
cairo_t *c;
void color(int v) {
    cairo_set_source_rgb(c, (v >> 16) / 255., ((v >> 8) & 255) / 255., (v & 255) / 255.);
}
void box(double x, double y, double w, double h, int col) {
    color(col);
    cairo_rectangle(c, x, y, w, h);
    cairo_fill(c);
}
void text(int x, int y, S s, int size = 17, int col = ink, int style = 0, int align = 0) {
    cairo_select_font_face(c, style == 2 ? "PT Sans Narrow" : "Ubuntu", CAIRO_FONT_SLANT_NORMAL,
                           style == 1 ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(c, size);
    cairo_text_extents_t e;
    cairo_text_extents(c, s, &e);
    color(col);
    cairo_move_to(c, x - e.x_advance * align / 2., y);
    cairo_show_text(c, s);
}
void button(int x, int y, int w, int h, S name, int a, bool active = false) {
    box(x, y, w, h, active ? blue : 0xa7b3bb);
    if (!active)
        box(x + 1, y + 1, w - 2, h - 2, white);
    text(x + w / 2, y + h / 2 + 6, name, 18, active ? white : ink, 1, 1);
    hit(x, y, w, h, a);
}
S value(float v, S suffix = "", int n = 3) {
    static char s[80];
    snprintf(s, sizeof s, "%.*f%s", n, double(v), suffix);
    if (char *p = strchr(s, '.'))
        *p = ',';
    return s;
}
void home() {
    int i = packet().label, k = 1, col = i == 2 ? green : red;
    char s[80];
    box(0, 45, 800, 102, white);
    box(0, 45, 6, 102, col);
    text(20, 74, "ÉTAT DU MOTEUR", 15, grey, 1);
    text(20, 118, states[i], (i == 2 || i == 1) ? 33 : 26, col, 1);
    box(393, 62, 1, 67, line);
    box(608, 62, 1, 67, line);
    text(410, 74, "HEURE CARTE", 15, grey, 1);
    text(410, 114, packet().hour, 23, ink, 2);
    text(625, 74, "PERSISTANCE", 15, grey, 1);
    snprintf(s, sizeof s, "%d fenêtre%s", streak(), streak() > 1 ? "s" : "");
    text(625, 114, s, 23, ink, 2);
    snprintf(s, sizeof s, "Évolution RMS · %s", axes[k]);
    text(19, 181, s, 19, ink, 1);
    int n = current() % 15 + 1, first = current() - n + 1;
    snprintf(s, sizeof s, "%d / 15", n);
    text(491, 181, s, 16, grey, 0, 2);
    float lim = .1f;
    for (int j = 0; j < n; j++)
        while (frames[first + j].values[k][0] > lim)
            lim *= 2;
    box(55, 202, 427, 155, white);
    for (int j = 0; j <= 4; j++) {
        int y = 202 + j * 155 / 4;
        box(55, y, 427, 1, 0xd6dfe4);
        text(47, y + 5, value((4 - j) * lim / 4, "", 3), 15, grey, 2, 2);
    }
    cairo_new_path(c);
    color(blue);
    cairo_set_line_width(c, 2);
    for (int j = 0; j < n; j++) {
        if (frames[first + j].label >= 5) {
            cairo_new_sub_path(c);
            continue;
        }
        cairo_line_to(c, 55 + 427. * j / 14, 357 - frames[first + j].values[k][0] * 155 / lim);
    }
    cairo_stroke(c);
    for (int j = 0; j < 15; j++) {
        int x = 55 + 427 * j / 14;
        if (j < n && frames[first + j].label < 5) {
            color(blue);
            cairo_arc(c, x, 357 - frames[first + j].values[k][0] * 155 / lim, 3, 0, 6.284);
            cairo_fill(c);
        }
        if (!j || j % 5 == 4)
            text(x, 379, value(j + 1, "", 0), 15, grey, 2, 1);
    }
    text(55, 401, "Amplitude en unités CSV · fenêtres de 320 ms", 15, grey);
    box(512, 164, 1, 236, line);
    snprintf(s, sizeof s, "RMS · %s", axes[k]);
    text(531, 182, s, 17, grey, 1);
    text(531, 222, value(packet().values[k][0], " unités CSV"), 31, ink, 2);
    text(531, 264, "Fréquence dominante", 17, grey, 1);
    text(531, 304, value(packet().values[k][6], " Hz"), 28, ink, 2);
    button(531, 344, 249, 56, "Voir le spectre", 40);
    hit(10, 155, 490, 250, 41);
}
void vibrations() {
    S modes[] = {"Signal", "0 – 200 Hz", "0 – 6 400 Hz"};
    int m = ui.mode, k = ui.axis;
    for (int j = 0; j < 3; j++)
        button(14 + j * 155, 57, 151, 50, modes[j], 20 + j, j == m);
    text(780, 88, m ? "Puissance relative (%) · Hz" : "Unités CSV · ms", 16, grey, 0, 2);
    box(54, 128, 699, 184, white);
    for (int j = 0; j <= 8; j++)
        box(54 + 699 * j / 8, 128, 1, 184, 0xd7e0e5);
    for (int j = 0; j <= 4; j++) {
        box(54, 128 + 46 * j, 699, 1, 0xd7e0e5);
        text(54 + 699 * j / 4, 333,
             value(j * (m == 0   ? 80
                        : m == 1 ? 50
                                 : 1600),
                   "", 0),
             15, grey, 2, 1);
    }
    float limit = .125f;
    for (float v : packet().signal[k])
        while (v > limit || v < -limit)
            limit *= 2;
    for (int j = 0; j < 3; j++)
        text(46, 133 + j * 92, value(m ? 100 - j * 50 : (1 - j) * limit, "", m ? 0 : 3), 13, grey,
             2, 2);
    if (!m) {
        cairo_new_path(c);
        color(blue);
        cairo_set_line_width(c, 1);
        for (int j = 0; j < 4096; j++)
            cairo_line_to(c, 54 + 699. * j / 4095, 220 - 92 * packet().signal[k][j] / limit);
        cairo_stroke(c);
    } else {
        int n = m == 1 ? 64 : 2048;
        auto p = packet().spectrum[k];
        float mx = 0;
        for (int j = 1; j <= n; j++)
            if (p[j] > mx)
                mx = p[j];
        if (mx > 0)
            for (int j = 1; j <= n; j++) {
                double h = p[j] / mx * 184;
                if (h > .05)
                    box(54 + 699. * j / n, 312 - h, 2, h, blue);
            }
    }
}
void analysis() {
    S labels[] = {"RMS",
                  "Écart-type",
                  "Excès de kurtosis",
                  "Asymétrie",
                  "Facteur de crête",
                  "Crête à crête",
                  "Dominante",
                  "0 – 100 Hz",
                  "100 – 500 Hz",
                  "500 – 1 500 Hz",
                  "1 500 – 3 000 Hz",
                  "3 000 – 6 400 Hz"};
    text(16, 81, "Signal temporel · unités CSV", 18, ink, 1);
    text(407, 81, "Spectre · part de l’énergie", 18, ink, 1);
    for (int j = 0; j < 12; j++) {
        int x = 16 + 391 * (j / 6), y = 96 + 40 * (j % 6);
        float v = packet().values[ui.axis][j];
        box(x, y, 376, 39, white);
        text(x + 10, y + 25, labels[j], 17, grey);
        text(x + 364, y + 26, j > 6 ? value(v * 100, " %", 2) : value(v, j == 6 ? " Hz" : ""), 19,
             ink, 2, 2);
    }
}
void history() {
    text(19, 79, "Dernière décision par enregistrement", 21, ink, 1);
    button(560, 53, 220, 38, "Retour au suivi", 50);
    for (int j = 0; j < 5; j++) {
        int y = 95 + 62 * j;
        box(19, y, 762, 58, white);
        char s[40];
        snprintf(s, sizeof s, "Source %d", j + 1);
        text(32, y + 36, s, 18, ink, 2);
        if (inCycle() <= 15 * j) {
            text(140, y + 36, "En attente", 17, grey);
            continue;
        }
        int n = inCycle() < 15 * (j + 1) ? inCycle() - 1 : 15 * j + 14;
        while (n >= 15 * j && frames[n].label >= 5)
            --n;
        if (n < 15 * j) {
            text(140, y + 36, "Aucune décision", 17, grey);
            continue;
        }
        int i = frames[n].label;
        text(140, y + 36, states[i], 19, i == 2 ? green : red, 1);
        text(631, y + 36, i == 2 ? "État normal" : "Défaut détecté", 15, grey, 0, 2);
        button(648, y + 3, 124, 52, "Consulter", 100 + n);
    }
}
void maintenance() {
    const auto &p = packet();
    S lab[] = {"Cortex-M4 · DSP (budget 60 ms)", "Cortex-A7 · SVM (budget 40 ms)",
               "Du dernier bloc à la décision", "Écarts DSP / indicateurs vérifiés",
               "Écarts SVM / décisions vérifiées"};
    text(20, 83, "Communication et calcul", 23, ink, 1);
    text(779, 83, finished ? "Relecture terminée" : "Résultats RPMsg", 19, ink, 1, 2);
    for (int j = 0; j < 5; j++) {
        int y = 98 + j * 46;
        box(19, y, 762, 45, white);
        text(32, y + 29, lab[j], 18);
        char v[80];
        if (j < 3)
            snprintf(v, sizeof v, "%s", value(j == 0 ? p.dsp : j == 1 ? p.ai : p.path, " ms"));
        else
            snprintf(v, sizeof v, "%u / %u", j == 3 ? p.errors : p.disagreements,
                     p.checked * (j == 3 ? 72u : 1u));
        text(764, y + 30, v, 19,
             ((j == 3 && p.errors) || (j == 4 && p.disagreements) || (j == 0 && p.dsp > 60) ||
              (j == 1 && p.ai > 40))
                 ? red
                 : ink,
             2, 2);
    }
    button(20, 346, 460, 55, "Retour au suivi", 50);
    button(495, 346, 285, 55, "Fermer", 60);
}
void render(cairo_t *cr) {
    c = cr;
    count = 0;
    int t = ui.tab;
    box(0, 0, 800, 480, 0xeff2f3);
    box(0, 0, 800, 45, ink);
    text(18, 30, "MOT-01", 21, white, 2);
    box(114, 10, 1, 25, grey);
    text(126, 29, "MAFAULDA", 19, white, 1);
    if (!failed && !finished)
        button(260, 1, 132, 43, paused ? "Reprendre" : "Pause", 70);
    char title[80];
    snprintf(title, sizeof title, "%s    %d / %d",
             failed          ? "ARRÊT"
             : paused        ? "PAUSE"
             : missing       ? "SIGNAL ABSENT"
             : waiting       ? "ATTENTE"
             : selected >= 0 ? "ARCHIVE"
             : finished      ? "FIN DU TEST"
                             : "EN COURS",
             received - inCycle() + current() + 1, totalFrames);
    text(780, 29, title, 19, white, 2, 2);
    if (failed || paused || waiting || missing || !received) {
        text(24, 147,
             failed    ? "Diagnostic indisponible"
             : paused  ? "Pause"
             : missing ? "Signal indisponible"
                       : "En attente",
             30, (failed || missing) ? red : ink, 1);
        text(24, 209,
             failed     ? "Vérifier le journal et la liaison RPMsg."
             : paused   ? "Relecture suspendue. Appuyer sur Reprendre pour continuer."
             : finished ? "Fin de la relecture. Consulter le journal."
                        : "Attente d’une fenêtre complète et valide.",
             19);
        button(22, 339, 755, 61, "Fermer", 60);
        return;
    }
    for (int j = 0; j < 5; j++) {
        int x = j * 160;
        box(x, 415, 160, 65, line);
        box(x + 1, 416, 159, 64, j == t ? blue : 0xdce2e5);
        text(x + 80, 454, tabs[j], 19, j == t ? white : ink, 1, 1);
        hit(x, 415, 160, 65, j);
    }
    if (selected >= 0) {
        button(402, 1, 154, 43, "Suivi", 50);
    }
    switch (t) {
    case 0:
        home();
        break;
    case 1:
        vibrations();
        break;
    case 2:
        analysis();
        break;
    case 3:
        history();
        break;
    case 4:
        maintenance();
        break;
    }
    if (t == 1 || t == 2)
        for (int j = 0; j < 6; j++)
            button(14 + 129 * j, 348, 125, 54, axes[j], 10 + j, j == ui.axis);
}
#endif
#ifndef PREVIEW
static bool sendCmd(unsigned kind, unsigned seq) {
    Command cmd{g_get_monotonic_time(), seq, kind};
    if (send(0, &cmd, sizeof cmd, MSG_NOSIGNAL) != sizeof cmd) {
        failed = true;
        return false;
    }
    return true;
}
static void resetView() {
    selected = -1;
    ui = State{};
    count = 0;
}
static void toggle() {
    if (finished || failed)
        return;
    paused = !paused;
    if (outstanding)
        discard = true;
    if (ack) {
        ackKind = 'X';
        painted = false;
        frames[(received - 1) % 75].label = REJECTED;
    }
    resetView();
    waiting = true;
    missing = false;
    lastValid = g_get_monotonic_time();
    nextRequest = lastValid + 100000;
    sendCmd(paused ? 'P' : 'R', received);
}
static int64_t tick = 0;
static size_t tickBytes = 0;
static bool payload = false, timedOut = false;
static bool expire(int64_t now) {
    if (paused || missing || discard || now - lastValid < 1000000)
        return false;
    missing = true;
    waiting = false;
    discard = true;
    timedOut = true;
    resetView();
    return true;
}
static bool pump() {
    auto now = g_get_monotonic_time();
    if (!lastValid)
        lastValid = now;
    if (!paused && !ack && !outstanding && now >= nextRequest && received < totalFrames) {
        if (!sendCmd('N', received + 1))
            return true;
        outstanding = true;
        payload = false;
        nextRequest = 0;
    }
    if (!outstanding)
        return false;
    // Lire tous les horodatages avant de flag la perte de signal
    while (!payload) {
        auto n = read(0, reinterpret_cast<char *>(&tick) + tickBytes, sizeof tick - tickBytes);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return expire(g_get_monotonic_time());
        if (n <= 0) {
            failed = true;
            count = 0;
            return true;
        }
        tickBytes += n;
        if (tickBytes == sizeof tick) {
            tickBytes = 0;
            if (!tick)
                payload = true;
            else if (tick > lastValid)
                lastValid = tick;
        }
    }
    bool changed = expire(g_get_monotonic_time());
    static Packet r{};
    while (part < sizeof r) {
        ssize_t n = read(0, reinterpret_cast<char *>(&r) + part, sizeof r - part);
        if (n < 0 && errno == EINTR)
            continue;
        if (n < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return changed;
        if (n <= 0) {
            failed = true;
            count = 0;
            return true;
        }
        part += n;
    }
    if (r.seq != unsigned(received + 1) || r.label > REJECTED) {
        failed = true;
        return true;
    }
    if (received && received % 75 == 0) {
        selected = -1;
        count = 0;
    }
    frames[received % 75] = r;
    ++received;
    part = 0;
    outstanding = false;
    finished = received == totalFrames;
    ack = true;
    painted = false;
    if (discard || paused || r.label == REJECTED) {
        if (r.label == REJECTED && !paused) {
            missing = true;
            waiting = false;
        }
        if (finished) {
            paused = false;
            missing = true;
            waiting = false;
        }
        frames[(received - 1) % 75].label = REJECTED;
        ackKind = timedOut ? 'T' : 'X';
        resetView();
    } else {
        waiting = missing = false;
        ackKind = 'H';
    }
    discard = false;
    timedOut = false;
    return true;
}
#ifndef HEADLESS
static gboolean poll_results(gpointer w) {
    if (!failed && !finished && pump())
        gtk_widget_queue_draw(GTK_WIDGET(w));
    return failed || finished ? G_SOURCE_REMOVE : G_SOURCE_CONTINUE;
}
static void afterPaint(GdkFrameClock *, gpointer w) {
    if (ack && painted) {
        ack = false;
        painted = false;
        if (!sendCmd(ackKind, received))
            gtk_widget_queue_draw(GTK_WIDGET(w));
    }
}
static gboolean draw(GtkWidget *w, cairo_t *cr, gpointer) {
    static bool connected = false;
    if (!connected) {
        GdkFrameClock *clock = gtk_widget_get_frame_clock(w);
        if (clock) {
            g_signal_connect(clock, "after-paint", G_CALLBACK(afterPaint), w);
            connected = true;
        }
    }
    cairo_save(cr);
    cairo_scale(cr, gtk_widget_get_allocated_width(w) / 800.,
                gtk_widget_get_allocated_height(w) / 480.);
    render(cr);
    cairo_restore(cr);
    if (ack) {
        if (ackKind != 'X' && ackKind != 'T')
            ackKind = ui.tab == 0 && selected < 0 ? 'A' : 'H';
        if (ackKind == 'A')
            wp::request(gtk_widget_get_window(gtk_widget_get_toplevel(w)), received,
                        packet().folder);
        painted = true;
    }
    return TRUE;
}
static gboolean touch(GtkWidget *w, GdkEventButton *e, gpointer) {
    if (e->button != 1 || e->type != GDK_BUTTON_PRESS)
        return FALSE;
    int a = actionAt(e->x * 800 / gtk_widget_get_allocated_width(w),
                     e->y * 480 / gtk_widget_get_allocated_height(w));
    if (a == 60) {
        gtk_widget_destroy(gtk_widget_get_toplevel(w));
        return TRUE;
    }
    if (a == 70)
        toggle();
    else if (!failed && !waiting && !missing && !paused)
        activate(a);
    gtk_widget_queue_draw(w);
    return TRUE;
}
int main(int argc, char **argv) {
    gtk_init(&argc, &argv);
    if (!wp::init(gdk_display_get_default())) {
        fprintf(stderr, "wp_presentation ou horloge monotone indisponible\n");
        return 2;
    }
    fprintf(stderr, "Weston : wp_presentation v1 CLOCK_MONOTONIC\n");
    auto win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    auto area = gtk_drawing_area_new();
    gtk_window_set_title(GTK_WINDOW(win), "Surveillance moteur");
    gtk_container_add(GTK_CONTAINER(win), area);
    gtk_widget_add_events(area, GDK_BUTTON_PRESS_MASK);
    g_signal_connect(area, "draw", G_CALLBACK(draw), nullptr);
    g_signal_connect(area, "button-press-event", G_CALLBACK(touch), nullptr);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), nullptr);
    gtk_window_fullscreen(GTK_WINDOW(win));
    auto channel = g_io_channel_unix_new(0);
    if (g_io_channel_set_flags(channel, G_IO_FLAG_NONBLOCK, nullptr) != G_IO_STATUS_NORMAL)
        return 2;
    g_io_channel_unref(channel);
    gtk_widget_show_all(win);
    g_timeout_add(20, poll_results, area);
    gtk_main();
    return failed ? 2 : 0;
}
#endif

#endif
