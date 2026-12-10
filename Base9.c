#include <ctype.h>
#include <gtk/gtk.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char letra;
    int valor;
    int cuenta;
} LetraInfo;

typedef struct {
    int total_letras;
    LetraInfo letras[26]; // A..Z (con Ñ mapeada a N)
    int grupo_total[10];  // 1..9
    double grupo_pct[10]; // 1..9

    int base_c[10];       // 1..9 (0..9)
    int bc_sub[3][10];    // 3 filas '-' bajo Base C.
    int puentes[10];      // |inclusion[k] - k|
    int evolucion[10];    // base_c[k] + cuenta de k en base_c

    int base_i[10];       // valor Base 9 de la letra en posición (inc > 0 ? inc : k)
    int bi_sub[3][10];    // 3 filas '-' bajo Base I.

    int ev_sub[3][10];    // 3 filas '-' bajo Evolución
} CartaBase9;

static CartaBase9 carta;
static GtkWidget *entry_nombre;
static GtkWidget *drawing_area;

/* Rangos de porcentaje por grupo 1..9:
   1: 10-12%, 2: 8%, 3: 10-12%, 4: 10-12%, 5: 17-20%,
   6: 8-10%, 7: 5-7%, 8: 8%, 9: 10-12% */
static const double pct_min_range[10] = {
    0.0, 10.0, 8.0, 10.0, 10.0, 17.0, 8.0, 5.0, 8.0, 10.0
};
static const double pct_max_range[10] = {
    0.0, 12.0, 8.0, 12.0, 12.0, 20.0, 10.0, 7.0, 8.0, 12.0
};

/* --- Lógica Base 9 --- */

static int valor_base9_char(char c) {
    switch (c) {
        case 'A': case 'J': case 'S': return 1;
        case 'B': case 'T': case 'K': return 2;
        case 'C': case 'U': case 'L': return 3;
        case 'D': case 'M': case 'V': return 4;
        case 'E': case 'W': case 'N': return 5;
        case 'F': case 'O': case 'X': return 6;
        case 'G': case 'P': case 'Y': return 7;
        case 'H': case 'Q': case 'Z': return 8;
        case 'I': case 'R':           return 9;
        default: return 0;
    }
}

static int reducir_base9(int n) {
    if (n <= 0) return 0;
    while (n > 9) {
        int s = 0;
        while (n > 0) {
            s += n % 10;
            n /= 10;
        }
        n = s;
    }
    return n;
}

/* Convierte UTF-8 básico a letra ASCII mayúscula (Á->A, É->E, Í->I, Ó->O, Ú->U, Ü->U, Ñ->N) */
static void extraer_letras_limpias(const char *input, char *out_letras, size_t max_len) {
    size_t idx = 0;
    const unsigned char *p = (const unsigned char *)input;

    while (*p && idx + 1 < max_len) {
        if (p[0] < 0x80) {
            unsigned char c = (unsigned char)toupper(p[0]);
            if (c >= 'A' && c <= 'Z') {
                out_letras[idx++] = (char)c;
            }
            p += 1;
        } else if (p[0] == 0xC3 && p[1] != 0) {
            unsigned char c2 = p[1];
            char mapped = 0;
            if (c2 == 0x81 || c2 == 0xA1) mapped = 'A';      // Á, á
            else if (c2 == 0x89 || c2 == 0xA9) mapped = 'E'; // É, é
            else if (c2 == 0x8D || c2 == 0xAD) mapped = 'I'; // Í, í
            else if (c2 == 0x93 || c2 == 0xB3) mapped = 'O'; // Ó, ó
            else if (c2 == 0x9A || c2 == 0xBA || c2 == 0x9C || c2 == 0xBC) mapped = 'U'; // Ú, ú, Ü, ü
            else if (c2 == 0x91 || c2 == 0xB1) mapped = 'N'; // Ñ, ñ
            if (mapped) {
                out_letras[idx++] = mapped;
            }
            p += 2;
        } else {
            p += 1;
        }
    }
    out_letras[idx] = '\0';
}

static void calcular_base9(const char *nombre_raw) {
    memset(&carta, 0, sizeof(carta));

    for (int i = 0; i < 26; i++) {
        char ch = (char)('A' + i);
        carta.letras[i].letra = ch;
        carta.letras[i].valor = valor_base9_char(ch);
        carta.letras[i].cuenta = 0;
    }

    char limpio[512];
    extraer_letras_limpias(nombre_raw, limpio, sizeof(limpio));
    int len = (int)strlen(limpio);
    carta.total_letras = len;

    for (int i = 0; i < len; i++) {
        int li = limpio[i] - 'A';
        if (li >= 0 && li < 26) {
            carta.letras[li].cuenta++;
        }
    }

    for (int i = 0; i < 26; i++) {
        int v = carta.letras[i].valor;
        if (v >= 1 && v <= 9) {
            carta.grupo_total[v] += carta.letras[i].cuenta;
        }
    }

    for (int k = 1; k <= 9; k++) {
        carta.grupo_pct[k] = (len > 0) ? ((double)carta.grupo_total[k] * 100.0 / (double)len) : 0.0;
        carta.base_c[k] = reducir_base9(carta.grupo_total[k]);
        carta.puentes[k] = abs(carta.grupo_total[k] - k);
    }

    // Filas '-' de Base Consciente (siempre buscan en carta.base_c[val])
    for (int r = 0; r < 3; r++) {
        const int *prev = (r == 0) ? carta.base_c : carta.bc_sub[r - 1];
        for (int k = 1; k <= 9; k++) {
            int val = prev[k];
            carta.bc_sub[r][k] = (val >= 1 && val <= 9) ? carta.base_c[val] : 0;
        }
    }

    // Evolución: Base C.[k] + cuántas veces aparece el número de casa k en Base C.
    for (int k = 1; k <= 9; k++) {
        int veces_k_en_bc = 0;
        for (int j = 1; j <= 9; j++) {
            if (carta.base_c[j] == k) {
                veces_k_en_bc++;
            }
        }
        carta.evolucion[k] = carta.base_c[k] + veces_k_en_bc;
    }

    // Filas '-' de Evolución (siempre buscan en carta.evolucion[val])
    for (int r = 0; r < 3; r++) {
        const int *prev = (r == 0) ? carta.evolucion : carta.ev_sub[r - 1];
        for (int k = 1; k <= 9; k++) {
            int val = prev[k];
            carta.ev_sub[r][k] = (val >= 1 && val <= 9) ? carta.evolucion[val] : 0;
        }
    }

    // Base Inconsciente: si inclusión > 0 usa inclusión[k]; si es 0 usa el número de casa k
    for (int k = 1; k <= 9; k++) {
        int pos = (carta.grupo_total[k] > 0) ? carta.grupo_total[k] : k;
        if (pos >= 1 && pos <= len) {
            char ch = limpio[pos - 1];
            carta.base_i[k] = valor_base9_char(ch);
        } else {
            carta.base_i[k] = 0;
        }
    }

    // Filas '-' de Base Inconsciente (siempre buscan en carta.base_i[val])
    for (int r = 0; r < 3; r++) {
        const int *prev = (r == 0) ? carta.base_i : carta.bi_sub[r - 1];
        for (int k = 1; k <= 9; k++) {
            int val = prev[k];
            carta.bi_sub[r][k] = (val >= 1 && val <= 9) ? carta.base_i[val] : 0;
        }
    }
}

/* --- Primitivas Cairo --- */

static void draw_text_box(cairo_t *cr, double x, double y, double w, double h,
                          const char *txt, double font_size, gboolean bold,
                          double r_bg, double g_bg, double b_bg,
                          double r_fg, double g_fg, double b_fg,
                          gboolean align_right) {
    cairo_new_path(cr);
    cairo_rectangle(cr, x, y, w, h);
    cairo_set_source_rgb(cr, r_bg, g_bg, b_bg);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.15, 0.15, 0.15);
    cairo_set_line_width(cr, 1.0);
    cairo_stroke(cr);

    cairo_new_path(cr);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, font_size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, txt, &ext);

    double tx;
    if (align_right) {
        tx = x + w - ext.width - ext.x_bearing - 6.0;
    } else {
        tx = x + (w - ext.width) / 2.0 - ext.x_bearing;
    }
    double ty = y + (h - ext.height) / 2.0 - ext.y_bearing;

    cairo_set_source_rgb(cr, r_fg, g_fg, b_fg);
    cairo_move_to(cr, tx, ty);
    cairo_show_text(cr, txt);
    cairo_new_path(cr);
}

static void render_diagram(cairo_t *cr, int width, int height) {
    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);

    double base_w = 820.0, base_h = 1140.0;
    double scale = fmin((double)width / base_w, (double)height / base_h);
    double ox = (width - base_w * scale) / 2.0;
    double oy = (height - base_h * scale) / 2.0;

    cairo_save(cr);
    cairo_translate(cr, ox, oy);
    cairo_scale(cr, scale, scale);

    // Título "Inclusión"
    draw_text_box(cr, 310.0, 10.0, 200.0, 32.0, "Inclusión", 20.0, TRUE,
                  1.0, 1.0, 1.0, 0.0, 0.0, 0.0, FALSE);

    // Cuadro de Inclusión: [banda 0..2][columna 0..2][fila 0..2]
    const char *grid_letters[3][3][3] = {
        { {"A", "J", "S"}, {"B", "T", "K"}, {"C", "U", "L"} },
        { {"D", "M", "V"}, {"E", "W", "N"}, {"F", "O", "X"} },
        { {"G", "P", "Y"}, {"H", "Q", "Z"}, {"I", "R", ""}  }
    };
    int grid_nums[3][3][3] = {
        { {1, 1, 1}, {2, 2, 2}, {3, 3, 3} },
        { {4, 4, 4}, {5, 5, 5}, {6, 6, 6} },
        { {7, 7, 7}, {8, 8, 8}, {9, 9, 0} }
    };

    double start_x = 70.0;
    double start_y = 48.0;
    double col_w = 680.0 / 3.0;
    double row_h = 21.0;
    double sum_h = 28.0;
    double cur_y = start_y;

    for (int band = 0; band < 3; band++) {
        for (int r = 0; r < 3; r++) {
            for (int c = 0; c < 3; c++) {
                double bx = start_x + c * col_w;
                double by = cur_y + r * row_h;
                const char *ch_s = grid_letters[band][c][r];
                int gnum = grid_nums[band][c][r];

                char lbl[32] = "";
                char cnt_s[16] = "";
                if (ch_s[0] != '\0') {
                    snprintf(lbl, sizeof(lbl), "%d- %s", gnum, ch_s);
                    int idx = ch_s[0] - 'A';
                    snprintf(cnt_s, sizeof(cnt_s), "%d", carta.letras[idx].cuenta);
                }

                draw_text_box(cr, bx, by, col_w * 0.72, row_h, lbl, 12.0, FALSE,
                              1.0, 1.0, 1.0, 0.0, 0.0, 0.0, FALSE);
                draw_text_box(cr, bx + col_w * 0.72, by, col_w * 0.28, row_h, cnt_s, 12.0, FALSE,
                              1.0, 1.0, 1.0, 0.0, 0.0, 0.0, TRUE);
            }
        }
        cur_y += 3.0 * row_h;

        // Fila resumen: Total grupo (verde claro) + Porcentaje según rango de cada casa
        for (int c = 0; c < 3; c++) {
            double bx = start_x + c * col_w;
            int g = band * 3 + c + 1;
            int tot = carta.grupo_total[g];
            double pct = carta.grupo_pct[g];

            char tot_buf[16];
            snprintf(tot_buf, sizeof(tot_buf), "%d", tot);
            draw_text_box(cr, bx, cur_y, col_w * 0.42, sum_h, tot_buf, 16.0, TRUE,
                          0.80, 0.96, 0.78, 0.0, 0.0, 0.0, FALSE);

            char pct_buf[32];
            snprintf(pct_buf, sizeof(pct_buf), "%.2f %%", pct);
            for (char *p = pct_buf; *p; p++) {
                if (*p == '.') *p = ',';
            }

            double pr = 1.0, pg = 1.0, pb = 1.0; // Blanco por defecto (dentro del rango)
            double fr = 0.0, fg = 0.0, fb = 0.0;
            if (pct > pct_max_range[g]) {
                pr = 0.92; pg = 0.06; pb = 0.04; // Rojo si supera el valor máximo
                fr = 1.0; fg = 1.0; fb = 1.0;
            } else if (pct < pct_min_range[g]) {
                pr = 0.02; pg = 0.72; pb = 0.98; // Azul si es inferior al valor mínimo
                fr = 0.0; fg = 0.0; fb = 0.0;
            }

            draw_text_box(cr, bx + col_w * 0.42, cur_y, col_w * 0.58, sum_h, pct_buf, 13.0, TRUE,
                          pr, pg, pb, fr, fg, fb, FALSE);
        }
        cur_y += sum_h;
    }

    // --- Tabla 1: Casas 1..9 (Base C., 3 filas '-', Puentes, Evolución) ---
    double t1_y = cur_y + 18.0;
    double lbl_w = 88.0;
    double cell_w = 640.0 / 9.0;
    double t_row_h = 23.0;

    draw_text_box(cr, start_x, t1_y, lbl_w, t_row_h, "Casas", 12.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", k);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, t1_y, cell_w, t_row_h, b, 12.0, TRUE,
                      0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    }

    double y_bc = t1_y + t_row_h;
    draw_text_box(cr, start_x, y_bc, lbl_w, t_row_h, "Base C.", 11.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", carta.base_c[k]);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, y_bc, cell_w, t_row_h, b, 13.0, TRUE,
                      1.0, 0.96, 0.82, 0.0, 0.0, 0.0, FALSE);
    }

    for (int r = 0; r < 3; r++) {
        double ry = y_bc + (r + 1) * t_row_h;
        draw_text_box(cr, start_x, ry, lbl_w, t_row_h, "-", 12.0, TRUE,
                      0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
        for (int k = 1; k <= 9; k++) {
            char b[8];
            snprintf(b, sizeof(b), "%d", carta.bc_sub[r][k]);
            draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, ry, cell_w, t_row_h, b, 12.0, TRUE,
                          0.80, 0.96, 0.78, 0.0, 0.0, 0.0, FALSE);
        }
    }

    double y_pu = y_bc + 4.0 * t_row_h;
    draw_text_box(cr, start_x, y_pu, lbl_w, t_row_h, "Puentes", 11.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", carta.puentes[k]);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, y_pu, cell_w, t_row_h, b, 12.0, TRUE,
                      0.99, 0.96, 0.56, 0.0, 0.0, 0.0, FALSE);
    }

    double y_ev = y_pu + t_row_h;
    draw_text_box(cr, start_x, y_ev, lbl_w, t_row_h, "Evolución", 11.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", carta.evolucion[k]);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, y_ev, cell_w, t_row_h, b, 12.0, TRUE,
                      0.98, 0.45, 0.04, 0.0, 0.0, 0.0, FALSE);
    }

    // --- Tabla 2: Casas 1..9 (Base I. + 3 filas '-') ---
    double t2_y = y_ev + t_row_h + 18.0;
    draw_text_box(cr, start_x, t2_y, lbl_w, t_row_h, "Casas", 12.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", k);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, t2_y, cell_w, t_row_h, b, 12.0, TRUE,
                      0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    }

    double y_bi = t2_y + t_row_h;
    draw_text_box(cr, start_x, y_bi, lbl_w, t_row_h, "Base I.", 11.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", carta.base_i[k]);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, y_bi, cell_w, t_row_h, b, 13.0, TRUE,
                      1.0, 0.96, 0.82, 0.0, 0.0, 0.0, FALSE);
    }

    for (int r = 0; r < 3; r++) {
        double ry = y_bi + (r + 1) * t_row_h;
        draw_text_box(cr, start_x, ry, lbl_w, t_row_h, "-", 12.0, TRUE,
                      0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
        for (int k = 1; k <= 9; k++) {
            char b[8];
            snprintf(b, sizeof(b), "%d", carta.bi_sub[r][k]);
            draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, ry, cell_w, t_row_h, b, 12.0, TRUE,
                          0.80, 0.96, 0.78, 0.0, 0.0, 0.0, FALSE);
        }
    }

    // --- Tabla 3: Casas 1..9 (Evolución + 3 filas '-') ---
    double t3_y = y_bi + 4.0 * t_row_h + 18.0;
    draw_text_box(cr, start_x, t3_y, lbl_w, t_row_h, "Casas", 12.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", k);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, t3_y, cell_w, t_row_h, b, 12.0, TRUE,
                      0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    }

    double y_ev2 = t3_y + t_row_h;
    draw_text_box(cr, start_x, y_ev2, lbl_w, t_row_h, "Evolución", 11.0, TRUE,
                  0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
    for (int k = 1; k <= 9; k++) {
        char b[8];
        snprintf(b, sizeof(b), "%d", carta.evolucion[k]);
        draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, y_ev2, cell_w, t_row_h, b, 13.0, TRUE,
                      0.98, 0.45, 0.04, 1.0, 1.0, 1.0, FALSE);
    }

    for (int r = 0; r < 3; r++) {
        double ry = y_ev2 + (r + 1) * t_row_h;
        draw_text_box(cr, start_x, ry, lbl_w, t_row_h, "-", 12.0, TRUE,
                      0.98, 0.62, 0.02, 0.0, 0.0, 0.0, FALSE);
        for (int k = 1; k <= 9; k++) {
            char b[8];
            snprintf(b, sizeof(b), "%d", carta.ev_sub[r][k]);
            draw_text_box(cr, start_x + lbl_w + (k - 1) * cell_w, ry, cell_w, t_row_h, b, 12.0, TRUE,
                          0.80, 0.96, 0.78, 0.0, 0.0, 0.0, FALSE);
        }
    }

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
    const char *txt = gtk_entry_get_text(GTK_ENTRY(entry_nombre));
    calcular_base9(txt);
    gtk_widget_queue_draw(drawing_area);
}

static void on_export_png_clicked(GtkWidget *widget, gpointer parent_win) {
    (void)widget;
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Guardar cuadro Base 9 como PNG",
        GTK_WINDOW(parent_win),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Guardar", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "base9_inclusion.png");

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 1260, 1710);
        cairo_t *cr = cairo_create(surf);
        render_diagram(cr, 1260, 1710);
        cairo_surface_write_to_png(surf, filename);
        cairo_destroy(cr);
        cairo_surface_destroy(surf);
        g_free(filename);
    }
    gtk_widget_destroy(dialog);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    const char *nombre_inicial = "John Smith";
    calcular_base9(nombre_inicial);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "Numerología Base 9 - Inclusión, Base C., Base I. y Evolución");
    gtk_window_set_default_size(GTK_WINDOW(win), 840, 1040);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_container_set_border_width(GTK_CONTAINER(hbox), 8);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);

    entry_nombre = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(entry_nombre), "Introduce el nombre completo...");
    gtk_entry_set_text(GTK_ENTRY(entry_nombre), nombre_inicial);

    GtkWidget *btn_calc = gtk_button_new_with_label("Calcular");
    GtkWidget *btn_png  = gtk_button_new_with_label("Guardar PNG");

    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Nombre:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_nombre, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), btn_calc, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(hbox), btn_png, FALSE, FALSE, 0);

    g_signal_connect(btn_calc,       "clicked",  G_CALLBACK(on_calcular_clicked), NULL);
    g_signal_connect(entry_nombre, "activate", G_CALLBACK(on_calcular_clicked), NULL);
    g_signal_connect(btn_png,        "clicked",  G_CALLBACK(on_export_png_clicked), win);

    drawing_area = gtk_drawing_area_new();
    gtk_box_pack_start(GTK_BOX(vbox), drawing_area, TRUE, TRUE, 0);
    g_signal_connect(drawing_area, "draw", G_CALLBACK(on_draw), NULL);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}