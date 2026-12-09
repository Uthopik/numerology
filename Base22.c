#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int raw;
    int val;
    int special;
    int c1;
    int c2;
} Nodo;

typedef struct {
    Nodo DIA, MES, ANO;
    Nodo EM, PES, PM;
    Nodo CIS, NE, CES, DE, BE;
    Nodo NR, PP;
    Nodo ND;
    Nodo CID, CED;
    Nodo NH, PED, NED;
} CartaBase22;

static CartaBase22 carta;
static GtkWidget *entry_dia;
static GtkWidget *entry_mes;
static GtkWidget *entry_ano;
static GtkWidget *drawing_area;

/* --- Lógica matemática Base 22 --- */

static int is_special_num(int n) {
    return (n == 26 || n == 30 || n == 33 || n == 40);
}

static int sum_digits(int n) {
    int s = 0;
    n = abs(n);
    while (n > 0) {
        s += n % 10;
        n /= 10;
    }
    return s;
}

static int to_base22(int n) {
    if (n == 0) return 22;
    n = abs(n);
    while (n > 22) {
        n = sum_digits(n);
    }
    return (n == 0) ? 22 : n;
}

static Nodo make_nodo(int n, int check_special) {
    Nodo res;
    res.raw = n;
    res.special = 0;

    if (n == 0) {
        res.val = 22;
    } else if (check_special && is_special_num(n)) {
        res.special = 1;
        res.val = sum_digits(n);
    } else {
        int cur = abs(n);
        while (cur > 22) {
            if (check_special && is_special_num(cur)) {
                res.raw = cur;
                res.special = 1;
                cur = sum_digits(cur);
                break;
            }
            cur = sum_digits(cur);
        }
        res.val = (cur == 0) ? 22 : cur;
    }

    int left = 22 - res.val;
    res.c1 = (left == 0) ? 22 : left;

    int right = abs(21 - res.val);
    res.c2 = (right == 0) ? 22 : right;

    return res;
}

static void fmt_nodo(Nodo n, char *buf, size_t len) {
    if (n.special) {
        snprintf(buf, len, "%d/%d", n.raw, n.val);
    } else {
        snprintf(buf, len, "%d", n.val);
    }
}

static int calc_nr(int d, int m, int y) {
    int v[3] = {d, m, y};
    for (int i = 0; i < 2; i++) {
        for (int j = i + 1; j < 3; j++) {
            if (v[i] < v[j]) {
                int tmp = v[i];
                v[i] = v[j];
                v[j] = tmp;
            }
        }
    }
    int a = v[0], b = v[1], c = v[2];
    int nr;
    if (a == b) {
        nr = abs(22 - c);
    } else {
        nr = abs(a - b - c);
    }
    return (nr == 0) ? 22 : to_base22(nr);
}

static void calcular_carta(int in_d, int in_m, int in_y) {
    carta.DIA = make_nodo(in_d, 1);
    carta.MES = make_nodo(in_m, 1);
    carta.ANO = make_nodo(in_y, 1);

    int dia = carta.DIA.val;
    int mes = carta.MES.val;
    int ano = carta.ANO.val;

    carta.NR  = make_nodo(calc_nr(dia, mes, ano), 0);
    carta.PP  = make_nodo(dia + mes + ano, 1);

    // Espejo superior (sumas + especiales 26/8, 30/3, 33/6, 40/4)
    carta.CIS = make_nodo(dia + mes, 1);
    carta.CES = make_nodo(mes + ano, 1);
    carta.PES = make_nodo(carta.CIS.val + carta.CES.val, 1);
    carta.NE  = make_nodo(dia + ano, 1);
    carta.EM  = make_nodo(carta.PES.val + carta.NR.val, 1);
    carta.PM  = make_nodo(carta.PES.val + carta.PP.val, 1);
    carta.DE  = make_nodo(carta.PP.val + carta.NE.val, 1);
    carta.BE  = make_nodo(carta.PP.val + mes, 1);

    // Espejo inferior (restas absolutas, 0 -> 22)
    carta.CID = make_nodo(abs(dia - mes), 0);
    carta.CED = make_nodo(abs(mes - ano), 0);
    carta.PED = make_nodo(abs(carta.CID.val - carta.CED.val), 0);
    carta.ND  = make_nodo(abs(dia - ano), 0);
    carta.NH  = make_nodo(abs(carta.PED.val - carta.NR.val), 0);
    carta.NED = make_nodo(abs(carta.PED.val - carta.PP.val), 0);
}

/* --- Primitivas de dibujo Cairo --- */

static void draw_centered_text(cairo_t *cr, double x, double y, const char *txt, double size, gboolean bold) {
    cairo_new_path(cr);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, txt, &ext);
    cairo_move_to(cr, x - (ext.width / 2.0 + ext.x_bearing), y - (ext.height / 2.0 + ext.y_bearing));
    cairo_show_text(cr, txt);
    cairo_new_path(cr);
}

static void draw_label_box(cairo_t *cr, double x, double y, double w, double h, const char *label) {
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_rectangle(cr, x - w / 2.0, y - h / 2.0, w, h);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 1.4);
    cairo_stroke(cr);
    draw_centered_text(cr, x, y, label, 12.0, FALSE);
}

static void draw_small_circles(cairo_t *cr, double x, double y, double dx, double dy, int c1, int c2) {
    char b1[8], b2[8];
    snprintf(b1, sizeof(b1), "%d", c1);
    snprintf(b2, sizeof(b2), "%d", c2);

    double r = 13.0;

    // Izquierdo (22 - n)
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_arc(cr, x - dx, y + dy, r, 0, 2 * M_PI);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
    draw_centered_text(cr, x - dx, y + dy, b1, 12.0, FALSE);

    // Derecho (|21 - n|)
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_arc(cr, x + dx, y + dy, r, 0, 2 * M_PI);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 1.5);
    cairo_stroke(cr);
    draw_centered_text(cr, x + dx, y + dy, b2, 12.0, FALSE);
}

static void draw_circle_node(cairo_t *cr, double x, double y, double r, Nodo n, const char *label, gboolean with_small) {
    if (with_small) {
        draw_small_circles(cr, x, y, 25.0, -37.0, n.c1, n.c2);
    }
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_arc(cr, x, y, r, 0, 2 * M_PI);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 2.2);
    cairo_stroke(cr);

    char buf[16];
    fmt_nodo(n, buf, sizeof(buf));
    draw_centered_text(cr, x, y, buf, n.special ? 20.0 : 25.0, FALSE);

    if (label && label[0]) {
        draw_label_box(cr, x, y + r + 14.0, 62.0, 20.0, label);
    }
}

static void draw_diamond_node(cairo_t *cr, double x, double y, Nodo n, const char *label, gboolean label_above) {
    draw_small_circles(cr, x, y, 24.0, -34.0, n.c1, n.c2);

    double rx = 46.0, ry = 28.0;
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_move_to(cr, x, y - ry);
    cairo_line_to(cr, x + rx, y);
    cairo_line_to(cr, x, y + ry);
    cairo_line_to(cr, x - rx, y);
    cairo_close_path(cr);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 2.2);
    cairo_stroke(cr);

    char buf[16];
    fmt_nodo(n, buf, sizeof(buf));
    draw_centered_text(cr, x, y, buf, n.special ? 20.0 : 24.0, FALSE);

    if (label_above) {
        draw_label_box(cr, x, y - ry - 32.0, 56.0, 20.0, label);
    } else {
        draw_label_box(cr, x, y + ry + 14.0, 56.0, 20.0, label);
    }
}

static void draw_triangle_down(cairo_t *cr, double x, double y, Nodo n, const char *label) {
    draw_small_circles(cr, x, y, 24.0, -37.0, n.c1, n.c2);

    double w = 36.0, top = y - 24.0, bot = y + 32.0;
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_move_to(cr, x - w, top);
    cairo_line_to(cr, x + w, top);
    cairo_line_to(cr, x, bot);
    cairo_close_path(cr);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 2.2);
    cairo_stroke(cr);

    char buf[16];
    fmt_nodo(n, buf, sizeof(buf));
    draw_centered_text(cr, x, y - 4.0, buf, n.special ? 20.0 : 25.0, FALSE);
    draw_label_box(cr, x, bot + 15.0, 56.0, 20.0, label);
}

static void draw_triangle_up(cairo_t *cr, double x, double y, Nodo n, const char *label) {
    double w = 38.0, top = y - 34.0, bot = y + 24.0;
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_move_to(cr, x, top);
    cairo_line_to(cr, x + w, bot);
    cairo_line_to(cr, x - w, bot);
    cairo_close_path(cr);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 2.2);
    cairo_stroke(cr);

    char buf[16];
    fmt_nodo(n, buf, sizeof(buf));
    draw_centered_text(cr, x, y + 7.0, buf, n.special ? 19.0 : 25.0, FALSE);
    draw_label_box(cr, x, bot + 15.0, 56.0, 20.0, label);
}

static void draw_arrow(cairo_t *cr, double x1, double y1, double x2, double y2) {
    cairo_new_path(cr);
    cairo_move_to(cr, x1, y1);
    cairo_line_to(cr, x2, y2);
    cairo_stroke(cr);

    double angle = atan2(y2 - y1, x2 - x1);
    double len = 8.0;
    cairo_move_to(cr, x2, y2);
    cairo_line_to(cr, x2 - len * cos(angle - 0.45), y2 - len * sin(angle - 0.45));
    cairo_line_to(cr, x2 - len * cos(angle + 0.45), y2 - len * sin(angle + 0.45));
    cairo_close_path(cr);
    cairo_fill(cr);
    cairo_new_path(cr);
}

static void render_diagram(cairo_t *cr, int width, int height) {
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);

    double base_w = 755.0, base_h = 980.0;
    double scale = fmin((double)width / base_w, (double)height / base_h);
    double ox = (width - base_w * scale) / 2.0;
    double oy = (height - base_h * scale) / 2.0;

    cairo_save(cr);
    cairo_translate(cr, ox, oy);
    cairo_scale(cr, scale, scale);

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    draw_centered_text(cr, 375.0, 28.0, "LA MÁSCARA Y EL ESPEJO", 20.0, TRUE);

    // Coordenadas de los nodos
    double x_left  = 90.0,  x_cis = 205.0, x_mid = 335.0, x_ces = 450.0;
    double x_right = 615.0, x_de_be = 655.0;
    double y_top  = 105.0;
    double y_s2   = 225.0;
    double y_ne   = 320.0;
    double y_be   = 375.0;
    double y_base = 525.0;
    double y_nd   = 675.0;
    double y_d2   = 785.0;
    double y_bot  = 905.0;

    // --- 1. Líneas de conexión ---
    cairo_new_path(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 1.8);

    // Horizontales superiores (EM - PES - PM) e inferiores (NH - PED - NED)
    cairo_move_to(cr, x_left, y_top);  cairo_line_to(cr, x_right, y_top);
    cairo_move_to(cr, x_left, y_bot);  cairo_line_to(cr, x_right, y_bot);

    // Verticales laterales principales (EM - NR - NH y PM - PP - NED)
    cairo_move_to(cr, x_left, y_top);  cairo_line_to(cr, x_left, y_bot);
    cairo_move_to(cr, x_right, y_top); cairo_line_to(cr, x_right, y_bot);

    // Vertical entre D.E. y B.E. (desplazado a la derecha) y unión a P.P.
    cairo_move_to(cr, x_de_be, y_s2);  cairo_line_to(cr, x_de_be, y_be);
    cairo_move_to(cr, x_de_be, y_be);  cairo_line_to(cr, x_right, y_base);

    // Pirámide superior: PES -> CIS, CES y CIS/CES -> DIA, MES, AÑO
    cairo_move_to(cr, x_mid, y_top);   cairo_line_to(cr, x_cis, y_s2);
    cairo_move_to(cr, x_mid, y_top);   cairo_line_to(cr, x_ces, y_s2);
    cairo_move_to(cr, x_cis, y_s2);    cairo_line_to(cr, x_cis, y_base);
    cairo_move_to(cr, x_cis, y_s2);    cairo_line_to(cr, x_mid, y_base);
    cairo_move_to(cr, x_ces, y_s2);    cairo_line_to(cr, x_mid, y_base);
    cairo_move_to(cr, x_ces, y_s2);    cairo_line_to(cr, x_ces, y_base);

    // Rombo NE: conectado a DIA, AÑO y línea quebrada hacia D.E.
    cairo_move_to(cr, x_mid, y_ne);    cairo_line_to(cr, x_cis, y_base);
    cairo_move_to(cr, x_mid, y_ne);    cairo_line_to(cr, x_ces, y_base);
    cairo_move_to(cr, x_mid, y_ne);    cairo_line_to(cr, 505.0, 355.0);
    cairo_line_to(cr, x_de_be, y_s2);

    // B.E.: conectado a MES
    cairo_move_to(cr, x_mid, y_base);  cairo_line_to(cr, x_de_be, y_be);

    // Rombo ND: conectado únicamente a DIA y AÑO (una línea por lado)
    cairo_move_to(cr, x_mid, y_nd);    cairo_line_to(cr, x_cis, y_base);
    cairo_move_to(cr, x_mid, y_nd);    cairo_line_to(cr, x_ces, y_base);

    // Pirámide inferior: DIA, MES, AÑO -> CID, CED -> PED
    cairo_move_to(cr, x_cis, y_base);  cairo_line_to(cr, x_cis, y_d2);
    cairo_move_to(cr, x_mid, y_base);  cairo_line_to(cr, x_cis, y_d2);
    cairo_move_to(cr, x_mid, y_base);  cairo_line_to(cr, x_ces, y_d2);
    cairo_move_to(cr, x_ces, y_base);  cairo_line_to(cr, x_ces, y_d2);
    cairo_move_to(cr, x_cis, y_d2);    cairo_line_to(cr, x_mid, y_bot);
    cairo_move_to(cr, x_ces, y_d2);    cairo_line_to(cr, x_mid, y_bot);
    cairo_stroke(cr);
    cairo_new_path(cr);

    // --- 2. Etiquetas Madre / Padre / YO ---
    draw_label_box(cr, 152.0, 432.0, 68.0, 22.0, "Madre");
    draw_arrow(cr, 196.0, 432.0, 196.0, 488.0);

    draw_label_box(cr, 502.0, 432.0, 68.0, 22.0, "Padre");
    draw_arrow(cr, 458.0, 432.0, 458.0, 488.0);

    draw_label_box(cr, x_mid, 405.0, 56.0, 22.0, "YO");
    cairo_new_path(cr);
    cairo_move_to(cr, x_mid - 16.0, 416.0);
    cairo_line_to(cr, x_mid, 458.0);
    cairo_line_to(cr, x_mid + 16.0, 416.0);
    cairo_stroke(cr);
    draw_arrow(cr, x_mid, 416.0, x_mid, 488.0);

    // --- 3. Nodos ---
    // Fila superior
    draw_circle_node(cr, x_left,  y_top, 32.0, carta.EM,  "E.M",    TRUE);
    draw_circle_node(cr, x_mid,   y_top, 32.0, carta.PES, "P.E.S.", TRUE);
    draw_circle_node(cr, x_right, y_top, 32.0, carta.PM,  "P.M",    TRUE);

    // Fila intermedia superior
    draw_circle_node(cr, x_cis,   y_s2,  32.0, carta.CIS, "C.I.S.", TRUE);
    draw_circle_node(cr, x_ces,   y_s2,  32.0, carta.CES, "C.E.S.", TRUE);
    draw_circle_node(cr, x_de_be, y_s2,  32.0, carta.DE,  "D.E.",   TRUE);

    // Rombo N.E. y círculo B.E.
    draw_diamond_node(cr, x_mid,  y_ne,  carta.NE, "N.E.", TRUE);
    draw_circle_node(cr, x_de_be, y_be,  32.0, carta.BE,  "B.E.",   TRUE);

    // Fila central: N.R., DIA, MES, AÑO, P.P.
    draw_triangle_down(cr, x_left, y_base, carta.NR, "N.R.");
    draw_circle_node(cr, x_cis, y_base, 32.0, carta.DIA, "DIA", FALSE);
    draw_circle_node(cr, x_mid, y_base, 32.0, carta.MES, "MES", FALSE);
    draw_circle_node(cr, x_ces, y_base, 32.0, carta.ANO, "AÑO", FALSE);
    draw_triangle_up(cr, x_right, y_base, carta.PP, "P.P.");

    // Rombo N.D.
    draw_diamond_node(cr, x_mid, y_nd, carta.ND, "N.D.", FALSE);

    // Fila intermedia inferior
    draw_circle_node(cr, x_cis, y_d2, 32.0, carta.CID, "C.I.D.", TRUE);
    draw_circle_node(cr, x_ces, y_d2, 32.0, carta.CED, "C.E.D.", TRUE);

    // Fila inferior
    draw_circle_node(cr, x_left,  y_bot, 32.0, carta.NH,  "N.H.",   TRUE);
    draw_circle_node(cr, x_mid,   y_bot, 32.0, carta.PED, "P.E.D.", TRUE);
    draw_circle_node(cr, x_right, y_bot, 32.0, carta.NED, "N.E.D.", TRUE);

    cairo_restore(cr);
}

/* --- Callbacks GTK --- */

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)data;
    int w = gtk_widget_get_allocated_width(widget);
    int h = gtk_widget_get_allocated_height(widget);
    render_diagram(cr, w, h);
    return FALSE;
}

static void on_calcular_clicked(GtkWidget *widget, gpointer data) {
    (void)widget;
    (void)data;
    const char *sd = gtk_entry_get_text(GTK_ENTRY(entry_dia));
    const char *sm = gtk_entry_get_text(GTK_ENTRY(entry_mes));
    const char *sy = gtk_entry_get_text(GTK_ENTRY(entry_ano));

    int d = atoi(sd);
    int m = atoi(sm);
    int y = atoi(sy);

    if (strchr(sd, '/') || strchr(sd, '-')) {
        if (sscanf(sd, "%d/%d/%d", &d, &m, &y) == 3 ||
            sscanf(sd, "%d-%d-%d", &d, &m, &y) == 3) {
            char b[16];
            snprintf(b, sizeof(b), "%d", d); gtk_entry_set_text(GTK_ENTRY(entry_dia), b);
            snprintf(b, sizeof(b), "%d", m); gtk_entry_set_text(GTK_ENTRY(entry_mes), b);
            snprintf(b, sizeof(b), "%d", y); gtk_entry_set_text(GTK_ENTRY(entry_ano), b);
        }
    }

    if (d <= 0) d = 1;
    if (m <= 0) m = 1;
    if (y <= 0) y = 1;

    calcular_carta(d, m, y);
    gtk_widget_queue_draw(drawing_area);
}

static void on_export_png_clicked(GtkWidget *widget, gpointer parent_win) {
    (void)widget;
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Guardar plantilla como PNG",
        GTK_WINDOW(parent_win),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Guardar", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "carta_base22.png");

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1130, 1470);
        cairo_t *cr = cairo_create(surf);
        render_diagram(cr, 1130, 1470);
        cairo_surface_write_to_png(surf, filename);
        cairo_destroy(cr);
        cairo_surface_destroy(surf);
        g_free(filename);
    }
    gtk_widget_destroy(dialog);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    calcular_carta(16, 6, 1982);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "Numerología Base 22 - La Máscara y el Espejo");
    gtk_window_set_default_size(GTK_WINDOW(win), 720, 940);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(hbox), 8);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);

    entry_dia = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_dia), 10);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_dia), "Día o DD/MM/AAAA");
    gtk_entry_set_text(GTK_ENTRY(entry_dia), "16");

    entry_mes = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_mes), 5);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_mes), "Mes");
    gtk_entry_set_text(GTK_ENTRY(entry_mes), "6");

    entry_ano = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_ano), 7);
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_ano), "Año");
    gtk_entry_set_text(GTK_ENTRY(entry_ano), "1982");

    GtkWidget *btn_calc = gtk_button_new_with_label("Calcular");
    GtkWidget *btn_png  = gtk_button_new_with_label("Guardar PNG");

    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Día:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_dia, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Mes:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_mes, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Año:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_ano, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), btn_calc, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(hbox), btn_png, FALSE, FALSE, 0);

    g_signal_connect(btn_calc,  "clicked",  G_CALLBACK(on_calcular_clicked), NULL);
    g_signal_connect(entry_dia, "activate", G_CALLBACK(on_calcular_clicked), NULL);
    g_signal_connect(entry_mes, "activate", G_CALLBACK(on_calcular_clicked), NULL);
    g_signal_connect(entry_ano, "activate", G_CALLBACK(on_calcular_clicked), NULL);
    g_signal_connect(btn_png,   "clicked",  G_CALLBACK(on_export_png_clicked), win);

    drawing_area = gtk_drawing_area_new();
    gtk_box_pack_start(GTK_BOX(vbox), drawing_area, TRUE, TRUE, 0);
    g_signal_connect(drawing_area, "draw", G_CALLBACK(on_draw), NULL);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}