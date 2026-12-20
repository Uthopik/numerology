#include <gtk/gtk.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char ch;
    int raw;      // valor 1..26
    int red;      // dígito básico 1..9
    int mark_x;   // 1 si al final de esta línea termina un nombre
} LetraLinea;

typedef struct {
    int raw;
    int mid;
    int red;
    int is_master;
} NumTri;

typedef struct {
    int edad;
    int ano;
    char exp[24];
} ExpRow;

typedef struct {
    char nombre_limpio[256];
    int dia_raw, mes_raw, ano_raw;
    NumTri mes_n, dia_n, ano_n, leccion;
    NumTri sq_juv, sq_fue, sq_sab;
    LetraLinea lineas[9]; // AB..IA
    ExpRow mayor[54];
    int n_mayor;
    ExpRow menor[18];
    int n_menor;
} TrianguloDivino;

static TrianguloDivino td;
static GtkWidget *entry_nombre;
static GtkWidget *entry_dia;
static GtkWidget *entry_mes;
static GtkWidget *entry_ano;
static GtkWidget *drawing_area;

static const double BASE_W = 760.0;
static const double TABLE_Y = 695.0;
static const double H_TOP = 42.0;
static const double H_SUB = 28.0;
static const double H_ROW = 24.0;

static const int EDAD_INI[9] = { 0,  9, 18, 27, 36, 45, 54, 63, 72};
static const int EDAD_FIN[9] = { 9, 18, 27, 36, 45, 54, 63, 72, 81};

static double get_logical_height(void) {
    int max_rows = td.n_mayor > td.n_menor ? td.n_mayor : td.n_menor;
    if (max_rows < 1) max_rows = 54;
    return TABLE_Y + H_TOP + H_SUB + max_rows * H_ROW + 24.0;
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

static int reduce_to_single(int n) {
    n = abs(n);
    if (n == 0) return 0;
    while (n > 9) {
        n = sum_digits(n);
    }
    return n;
}

static NumTri make_num(int raw, int preserve_master) {
    NumTri res;
    res.raw = abs(raw);
    res.mid = 0;
    res.is_master = 0;

    if (preserve_master && (res.raw == 11 || res.raw == 22 || res.raw == 33)) {
        res.is_master = 1;
        res.red = reduce_to_single(res.raw);
        return res;
    }

    int cur = res.raw;
    if (cur > 9) {
        int s1 = sum_digits(cur);
        if (preserve_master && (s1 == 11 || s1 == 22 || s1 == 33)) {
            res.is_master = 1;
            res.mid = s1;
            res.red = reduce_to_single(s1);
            return res;
        }
        if (s1 > 9) {
            res.mid = s1;
            res.red = reduce_to_single(s1);
        } else {
            res.red = s1;
        }
    } else {
        res.red = cur;
    }
    return res;
}

static void fmt_num(NumTri n, char *buf, size_t len) {
    if (n.raw <= 9) {
        snprintf(buf, len, "%d", n.raw);
    } else if (n.is_master && (n.raw == 11 || n.raw == 22 || n.raw == 33)) {
        snprintf(buf, len, "%d", n.raw);
    } else if (n.is_master && n.mid > 0) {
        snprintf(buf, len, "%d/%d", n.raw, n.mid);
    } else if (n.mid > 0) {
        snprintf(buf, len, "%d/%d/%d", n.raw, n.mid, n.red);
    } else {
        snprintf(buf, len, "%d/%d", n.raw, n.red);
    }
}

static void fmt_exp(NumTri n, char *buf, size_t len) {
    if (n.raw <= 9) {
        snprintf(buf, len, "%d", n.raw);
    } else if (n.mid > 0) {
        snprintf(buf, len, "%d/%d/%d", n.raw, n.mid, n.red);
    } else {
        snprintf(buf, len, "%d/%d/%d", n.raw, n.red, n.red);
    }
}

static void limpiar_nombre(const char *src, char *dst, size_t dst_len) {
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 1 < dst_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (c == 0xC3 && src[i + 1] != '\0') {
            unsigned char n = (unsigned char)src[++i];
            if (n == 0x81 || n == 0xA1 || n == 0x80 || n == 0xA0 || n == 0x84 || n == 0xA4 || n == 0x82 || n == 0xA2)
                dst[j++] = 'A';
            else if (n == 0x89 || n == 0xA9 || n == 0x88 || n == 0xA8 || n == 0x8B || n == 0xAB || n == 0x8A || n == 0xAA)
                dst[j++] = 'E';
            else if (n == 0x8D || n == 0xAD || n == 0x8C || n == 0xAC || n == 0x8F || n == 0xAF || n == 0x8E || n == 0xAE)
                dst[j++] = 'I';
            else if (n == 0x93 || n == 0xB3 || n == 0x92 || n == 0xB2 || n == 0x96 || n == 0xB6 || n == 0x94 || n == 0xB4)
                dst[j++] = 'O';
            else if (n == 0x9A || n == 0xBA || n == 0x99 || n == 0xB9 || n == 0x9C || n == 0xBC || n == 0x9B || n == 0xBB)
                dst[j++] = 'U';
            else if (n == 0x91 || n == 0xB1)
                dst[j++] = 'N';
            else if (n == 0x87 || n == 0xA7)
                dst[j++] = 'C';
        } else if (isalpha(c)) {
            dst[j++] = (char)toupper(c);
        } else if (isspace(c)) {
            if (j > 0 && dst[j - 1] != ' ')
                dst[j++] = ' ';
        }
    }
    while (j > 0 && dst[j - 1] == ' ') j--;
    dst[j] = '\0';
}

static int cmp_exp_row(const void *a, const void *b) {
    const ExpRow *ea = (const ExpRow *)a;
    const ExpRow *eb = (const ExpRow *)b;
    if (ea->edad != eb->edad) return ea->edad - eb->edad;
    return strcmp(ea->exp, eb->exp);
}

static void calcular_triangulo(const char *nombre_raw, int d, int m, int y) {
    memset(&td, 0, sizeof(td));
    limpiar_nombre(nombre_raw, td.nombre_limpio, sizeof(td.nombre_limpio));
    if (td.nombre_limpio[0] == '\0') {
        strcpy(td.nombre_limpio, "ADA WYNN");
    }

    td.dia_raw = (d > 0) ? d : 1;
    td.mes_raw = (m > 0) ? m : 1;
    td.ano_raw = (y > 0) ? y : 1940;

    td.mes_n = make_num(td.mes_raw, 0);
    td.dia_n = make_num(td.dia_raw, 0);
    td.ano_n = make_num(sum_digits(td.ano_raw), 0);
    td.leccion = make_num(td.mes_n.raw + td.dia_n.raw + td.ano_n.raw, 1);

    char letters[256];
    int end_word[256];
    int n_letters = 0;

    for (size_t i = 0; td.nombre_limpio[i] != '\0'; i++) {
        char ch = td.nombre_limpio[i];
        if (ch >= 'A' && ch <= 'Z') {
            letters[n_letters] = ch;
            char next = td.nombre_limpio[i + 1];
            end_word[n_letters] = (next == ' ' || next == '\0') ? 1 : 0;
            n_letters++;
        }
    }
    if (n_letters == 0) {
        letters[0] = 'A';
        end_word[0] = 1;
        n_letters = 1;
    }

    for (int i = 0; i < 9; i++) {
        int idx = i % n_letters;
        char ch = letters[idx];
        int raw = (ch - 'A') + 1;
        td.lineas[i].ch = ch;
        td.lineas[i].raw = raw;
        td.lineas[i].red = reduce_to_single(raw);
        td.lineas[i].mark_x = end_word[idx];
    }

    int sum_juv = td.lineas[0].raw + td.lineas[1].raw + td.lineas[2].raw + td.mes_n.raw;
    int sum_fue = td.lineas[3].raw + td.lineas[4].raw + td.lineas[5].raw + td.dia_n.raw;
    int sum_sab = td.lineas[6].raw + td.lineas[7].raw + td.lineas[8].raw + td.ano_n.raw;

    td.sq_juv = make_num(sum_juv, 1);
    td.sq_fue = make_num(sum_fue, 1);
    td.sq_sab = make_num(sum_sab, 1);

    td.n_mayor = 0;
    td.n_menor = 0;

    for (int i = 0; i < 9; i++) {
        int e1 = EDAD_INI[i];
        int e2 = EDAD_FIN[i];
        int sq_idx = i / 3;
        NumTri sq = (sq_idx == 0) ? td.sq_juv : (sq_idx == 1 ? td.sq_fue : td.sq_sab);
        NumTri side = (sq_idx == 0) ? td.mes_n : (sq_idx == 1 ? td.dia_n : td.ano_n);
        NumTri lec = td.leccion;

        NumTri trio[3] = { sq, side, lec };
        for (int k = 0; k < 3; k++) {
            char ex[24];
            fmt_exp(trio[k], ex, sizeof(ex));
            int a = e1 + trio[k].red;
            int b = e2 - trio[k].red;

            td.mayor[td.n_mayor].edad = a;
            td.mayor[td.n_mayor].ano = td.ano_raw + a;
            strcpy(td.mayor[td.n_mayor].exp, ex);
            td.n_mayor++;

            td.mayor[td.n_mayor].edad = b;
            td.mayor[td.n_mayor].ano = td.ano_raw + b;
            strcpy(td.mayor[td.n_mayor].exp, ex);
            td.n_mayor++;
        }

        LetraLinea l = td.lineas[i];
        int a = e1 + l.red;
        int b = e2 - l.red;
        int e_low  = (a <= b) ? a : b;
        int e_high = (a <= b) ? b : a;

        NumTri exp_low  = make_num(l.raw + sq.raw, 1);
        NumTri exp_high = make_num(l.raw + side.raw, 1);

        td.menor[td.n_menor].edad = e_low;
        td.menor[td.n_menor].ano = td.ano_raw + e_low;
        fmt_exp(exp_low, td.menor[td.n_menor].exp, sizeof(td.menor[td.n_menor].exp));
        td.n_menor++;

        td.menor[td.n_menor].edad = e_high;
        td.menor[td.n_menor].ano = td.ano_raw + e_high;
        fmt_exp(exp_high, td.menor[td.n_menor].exp, sizeof(td.menor[td.n_menor].exp));
        td.n_menor++;
    }

    qsort(td.mayor, td.n_mayor, sizeof(ExpRow), cmp_exp_row);
    qsort(td.menor, td.n_menor, sizeof(ExpRow), cmp_exp_row);
}

/* --- Dibujo Cairo --- */

static void draw_centered_text(cairo_t *cr, double x, double y, const char *txt, double size, gboolean bold, double angle) {
    cairo_save(cr);
    cairo_translate(cr, x, y);
    if (angle != 0.0) cairo_rotate(cr, angle);
    cairo_select_font_face(cr, "Sans", CAIRO_FONT_SLANT_NORMAL,
                           bold ? CAIRO_FONT_WEIGHT_BOLD : CAIRO_FONT_WEIGHT_NORMAL);
    cairo_set_font_size(cr, size);
    cairo_text_extents_t ext;
    cairo_text_extents(cr, txt, &ext);
    cairo_move_to(cr, -(ext.width / 2.0 + ext.x_bearing), -(ext.height / 2.0 + ext.y_bearing));
    cairo_show_text(cr, txt);
    cairo_restore(cr);
}

static void draw_cell(cairo_t *cr, double x, double y, double w, double h,
                      double r, double g, double b, const char *txt, double fsize, gboolean bold, double lw) {
    cairo_set_source_rgb(cr, r, g, b);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill_preserve(cr);
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, lw);
    cairo_stroke(cr);
    if (txt && txt[0]) {
        draw_centered_text(cr, x + w / 2.0, y + h / 2.0, txt, fsize, bold, 0.0);
    }
}

static void fmt_letra(LetraLinea l, char *buf, size_t len) {
    if (l.raw <= 9) {
        snprintf(buf, len, "%c=%d", l.ch, l.raw);
    } else {
        snprintf(buf, len, "%c=%d/%d", l.ch, l.raw, l.red);
    }
}

static void render_todo(cairo_t *cr, int width) {
    // Escala 1:1 si la ventana es >= 760px; solo reduce si es más estrecha
    double scale = (width < (int)BASE_W) ? ((double)width / BASE_W) : 1.0;
    double ox = ((double)width - BASE_W * scale) / 2.0;

    cairo_set_source_rgb(cr, 1.0, 1.0, 1.0);
    cairo_paint(cr);

    cairo_save(cr);
    cairo_translate(cr, ox, 0.0);
    cairo_scale(cr, scale, scale);

    // Título arriba con holgura respecto al vértice superior I
    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    draw_centered_text(cr, 380.0, 26.0, "EL TRIÁNGULO DIVINO", 19.0, TRUE, 0.0);

    // Desplazado hacia abajo (Ay = 285) para no tocar el título ni la letra I
    double Ax = 230.0, Ay = 285.0;
    double Dx = 230.0, Dy = 435.0;
    double Gx = 430.0, Gy = 435.0;

    double Bx = Ax - 150.0, By = Ay;
    double Cx = Dx - 150.0, Cy = Dy;

    double Ex = Dx, Ey = Dy + 200.0;
    double Fx = Gx, Fy = Gy + 200.0;

    double Ix = Ax + 150.0, Iy = Ay - 200.0;
    double Hx = Gx + 150.0, Hy = Gy - 200.0;

    cairo_set_line_width(cr, 2.0);
    cairo_set_source_rgb(cr, 0.1, 0.1, 0.1);

    // Juventud
    cairo_move_to(cr, Ax, Ay); cairo_line_to(cr, Bx, By); cairo_line_to(cr, Cx, Cy); cairo_line_to(cr, Dx, Dy);
    cairo_close_path(cr); cairo_stroke(cr);

    // Fuerza
    cairo_move_to(cr, Dx, Dy); cairo_line_to(cr, Ex, Ey); cairo_line_to(cr, Fx, Fy); cairo_line_to(cr, Gx, Gy);
    cairo_close_path(cr); cairo_stroke(cr);

    // Sabiduría
    cairo_move_to(cr, Gx, Gy); cairo_line_to(cr, Hx, Hy); cairo_line_to(cr, Ix, Iy); cairo_line_to(cr, Ax, Ay);
    cairo_close_path(cr); cairo_stroke(cr);

    draw_centered_text(cr, Ax - 10, Ay - 12, "A", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Bx - 14, By - 10, "B", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Cx - 14, Cy + 12, "C", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Dx - 14, Dy + 14, "D", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Ex - 12, Ey + 14, "E", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Fx + 12, Fy + 14, "F", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Gx + 14, Gy + 12, "G", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Hx + 16, Hy,      "H", 14.0, TRUE, 0.0);
    draw_centered_text(cr, Ix + 4,  Iy - 14, "I", 14.0, TRUE, 0.0);

    cairo_set_source_rgb(cr, 0.35, 0.35, 0.35);
    draw_centered_text(cr, Ax - 14, Ay + 14, "0",  11.0, FALSE, 0.0);
    draw_centered_text(cr, Bx + 14, By + 14, "9",  11.0, FALSE, 0.0);
    draw_centered_text(cr, Cx + 16, Cy - 14, "18", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Dx + 16, Dy + 16, "27", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Ex + 16, Ey - 14, "36", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Fx - 16, Fy - 14, "45", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Gx - 10, Gy - 18, "54", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Hx - 20, Hy + 2,  "63", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Ix - 4,  Iy + 20, "72", 11.0, FALSE, 0.0);
    draw_centered_text(cr, Ax + 22, Ay - 2,  "81", 11.0, FALSE, 0.0);

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    char b[32];
    fmt_letra(td.lineas[0], b, sizeof(b)); draw_centered_text(cr, (Ax + Bx) / 2.0, Ay - 16.0, b, 13.0, TRUE, 0.0);
    fmt_letra(td.lineas[1], b, sizeof(b)); draw_centered_text(cr, Bx - 28.0, (By + Cy) / 2.0, b, 13.0, TRUE, 0.0);
    fmt_letra(td.lineas[2], b, sizeof(b)); draw_centered_text(cr, (Cx + Dx) / 2.0, Cy + 18.0, b, 13.0, TRUE, 0.0);
    fmt_letra(td.lineas[3], b, sizeof(b)); draw_centered_text(cr, Dx - 34.0, (Dy + Ey) / 2.0, b, 13.0, TRUE, 0.0);
    fmt_letra(td.lineas[4], b, sizeof(b)); draw_centered_text(cr, (Ex + Fx) / 2.0, Ey + 18.0, b, 13.0, TRUE, 0.0);
    fmt_letra(td.lineas[5], b, sizeof(b)); draw_centered_text(cr, Gx + 34.0, (Gy + Fy) / 2.0, b, 13.0, TRUE, 0.0);

    double ang_gh = atan2(Hy - Gy, Hx - Gx);
    double ang_hi = atan2(Iy - Hy, Ix - Hx);
    double ang_ia = atan2(Ay - Iy, Ax - Ix);

    fmt_letra(td.lineas[6], b, sizeof(b));
    draw_centered_text(cr, (Gx + Hx) / 2.0 + 20.0, (Gy + Hy) / 2.0 + 16.0, b, 13.0, TRUE, ang_gh);
    fmt_letra(td.lineas[7], b, sizeof(b));
    draw_centered_text(cr, (Hx + Ix) / 2.0 + 18.0, (Hy + Iy) / 2.0 - 16.0, b, 13.0, TRUE, ang_hi + M_PI);
    fmt_letra(td.lineas[8], b, sizeof(b));
    draw_centered_text(cr, (Ix + Ax) / 2.0 - 20.0, (Iy + Ay) / 2.0 - 16.0, b, 13.0, TRUE, ang_ia + M_PI);

    double vx[9] = {Bx, Cx, Dx, Ex, Fx, Gx, Hx, Ix, Ax};
    double vy[9] = {By, Cy, Dy, Ey, Fy, Gy, Hy, Iy, Ay};
    cairo_set_source_rgb(cr, 0.82, 0.08, 0.08);
    for (int i = 0; i < 9; i++) {
        if (td.lineas[i].mark_x) {
            draw_centered_text(cr, vx[i], vy[i], "X", 17.0, TRUE, 0.0);
        }
    }

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    fmt_num(td.mes_n, b, sizeof(b));
    draw_centered_text(cr, Ax - 22.0, (Ay + Dy) / 2.0, b, 12.0, TRUE, 0.0);
    fmt_num(td.dia_n, b, sizeof(b));
    draw_centered_text(cr, (Dx + Gx) / 2.0, Dy - 14.0, b, 12.0, TRUE, 0.0);
    fmt_num(td.ano_n, b, sizeof(b));
    char b_ano[48];
    snprintf(b_ano, sizeof(b_ano), "%d=%s", td.ano_raw, b);
    draw_centered_text(cr, (Ax + Gx) / 2.0 + 6.0, (Ay + Gy) / 2.0 - 14.0, b_ano, 12.0, TRUE, atan2(Gy - Ay, Gx - Ax));

    fmt_num(td.sq_juv, b, sizeof(b));
    draw_centered_text(cr, (Ax + Cx) / 2.0, (Ay + Cy) / 2.0, b, 20.0, TRUE, 0.0);
    draw_centered_text(cr, (Ax + Cx) / 2.0, (Ay + Cy) / 2.0 + 22.0, "Juventud", 10.0, FALSE, 0.0);

    fmt_num(td.sq_fue, b, sizeof(b));
    draw_centered_text(cr, (Dx + Fx) / 2.0, (Dy + Fy) / 2.0, b, 20.0, TRUE, 0.0);
    draw_centered_text(cr, (Dx + Fx) / 2.0, (Dy + Fy) / 2.0 + 22.0, "Fuerza", 10.0, FALSE, 0.0);

    fmt_num(td.sq_sab, b, sizeof(b));
    draw_centered_text(cr, (Ax + Hx) / 2.0, (Ay + Hy) / 2.0, b, 20.0, TRUE, 0.0);
    draw_centered_text(cr, (Ax + Hx) / 2.0, (Ay + Hy) / 2.0 + 22.0, "Sabiduría", 10.0, FALSE, 0.0);

    fmt_num(td.leccion, b, sizeof(b));
    draw_centered_text(cr, Ax + 66.0, Dy - 46.0, b, 18.0, TRUE, 0.0);

    // Tabla inferior: Proceso Mayor | Proceso Menor
    double tx = 20.0;
    double ty = TABLE_Y;
    double tw = 720.0;
    double half = tw / 2.0;
    double cw = half / 3.0;

    draw_cell(cr, tx,        ty, half, H_TOP, 1.0, 1.0, 1.0, "Proceso Mayor", 20.0, TRUE, 2.2);
    draw_cell(cr, tx + half, ty, half, H_TOP, 1.0, 1.0, 1.0, "Proceso Menor", 20.0, TRUE, 2.2);

    double sy = ty + H_TOP;
    draw_cell(cr, tx,          sy, cw, H_SUB, 1.0, 0.56, 0.0, "Edad",        13.0, TRUE, 1.5);
    draw_cell(cr, tx + cw,     sy, cw, H_SUB, 1.0, 0.56, 0.0, "Año",         13.0, TRUE, 1.5);
    draw_cell(cr, tx + 2 * cw, sy, cw, H_SUB, 1.0, 0.56, 0.0, "Experiencia", 13.0, TRUE, 1.5);

    draw_cell(cr, tx + half,          sy, cw, H_SUB, 1.0, 0.56, 0.0, "Edad",        13.0, TRUE, 1.5);
    draw_cell(cr, tx + half + cw,     sy, cw, H_SUB, 1.0, 0.56, 0.0, "Año",         13.0, TRUE, 1.5);
    draw_cell(cr, tx + half + 2 * cw, sy, cw, H_SUB, 1.0, 0.56, 0.0, "Experiencia", 13.0, TRUE, 1.5);

    int max_rows = td.n_mayor > td.n_menor ? td.n_mayor : td.n_menor;
    double ry = sy + H_SUB;

    for (int i = 0; i < max_rows; i++) {
        char be[16], ba[16];
        if (i < td.n_mayor) {
            snprintf(be, sizeof(be), "%d", td.mayor[i].edad);
            snprintf(ba, sizeof(ba), "%d", td.mayor[i].ano);
            draw_cell(cr, tx,          ry, cw, H_ROW, 0.84, 1.0, 0.84, be,               12.5, TRUE, 1.0);
            draw_cell(cr, tx + cw,     ry, cw, H_ROW, 1.0,  0.86, 0.12, ba,              12.5, TRUE, 1.0);
            draw_cell(cr, tx + 2 * cw, ry, cw, H_ROW, 0.80, 0.62, 1.0, td.mayor[i].exp, 12.5, TRUE, 1.0);
        } else {
            draw_cell(cr, tx,          ry, cw, H_ROW, 1.0, 1.0, 1.0, "", 12.0, FALSE, 0.8);
            draw_cell(cr, tx + cw,     ry, cw, H_ROW, 1.0, 1.0, 1.0, "", 12.0, FALSE, 0.8);
            draw_cell(cr, tx + 2 * cw, ry, cw, H_ROW, 1.0, 1.0, 1.0, "", 12.0, FALSE, 0.8);
        }

        if (i < td.n_menor) {
            snprintf(be, sizeof(be), "%d", td.menor[i].edad);
            snprintf(ba, sizeof(ba), "%d", td.menor[i].ano);
            draw_cell(cr, tx + half,          ry, cw, H_ROW, 0.84, 1.0, 0.84, be,               12.5, TRUE, 1.0);
            draw_cell(cr, tx + half + cw,     ry, cw, H_ROW, 1.0,  0.86, 0.12, ba,              12.5, TRUE, 1.0);
            draw_cell(cr, tx + half + 2 * cw, ry, cw, H_ROW, 0.80, 0.62, 1.0, td.menor[i].exp, 12.5, TRUE, 1.0);
        } else {
            draw_cell(cr, tx + half,          ry, cw, H_ROW, 1.0, 1.0, 1.0, "", 12.0, FALSE, 0.8);
            draw_cell(cr, tx + half + cw,     ry, cw, H_ROW, 1.0, 1.0, 1.0, "", 12.0, FALSE, 0.8);
            draw_cell(cr, tx + half + 2 * cw, ry, cw, H_ROW, 1.0, 1.0, 1.0, "", 12.0, FALSE, 0.8);
        }
        ry += H_ROW;
    }

    cairo_set_source_rgb(cr, 0.0, 0.0, 0.0);
    cairo_set_line_width(cr, 2.2);
    cairo_move_to(cr, tx + half, ty);
    cairo_line_to(cr, tx + half, ry);
    cairo_stroke(cr);

    cairo_rectangle(cr, tx, ty, tw, ry - ty);
    cairo_stroke(cr);

    cairo_restore(cr);
}

/* --- Callbacks GTK --- */

static gboolean on_draw(GtkWidget *widget, cairo_t *cr, gpointer data) {
    (void)data;
    int w = gtk_widget_get_allocated_width(widget);
    if (w < 200) w = (int)BASE_W;
    render_todo(cr, w);
    return FALSE;
}

static void on_calcular(GtkWidget *widget, gpointer data) {
    (void)widget; (void)data;
    const char *nom = gtk_entry_get_text(GTK_ENTRY(entry_nombre));
    const char *sd = gtk_entry_get_text(GTK_ENTRY(entry_dia));
    const char *sm = gtk_entry_get_text(GTK_ENTRY(entry_mes));
    const char *sy = gtk_entry_get_text(GTK_ENTRY(entry_ano));

    int d = atoi(sd), m = atoi(sm), y = atoi(sy);
    if (d <= 0) d = 1;
    if (m <= 0) m = 1;
    if (y <= 0) y = 1940;

    calcular_triangulo(nom, d, m, y);
    gtk_widget_set_size_request(drawing_area, (int)BASE_W, (int)ceil(get_logical_height()));
    gtk_widget_queue_draw(drawing_area);
}

static void on_export_png(GtkWidget *widget, gpointer parent_win) {
    (void)widget;
    GtkWidget *dialog = gtk_file_chooser_dialog_new(
        "Guardar Triángulo Divino como PNG",
        GTK_WINDOW(parent_win),
        GTK_FILE_CHOOSER_ACTION_SAVE,
        "_Cancelar", GTK_RESPONSE_CANCEL,
        "_Guardar", GTK_RESPONSE_ACCEPT,
        NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(dialog), TRUE);
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(dialog), "triangulo_divino.png");

    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        char *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        int png_w = (int)BASE_W;
        int png_h = (int)ceil(get_logical_height());
        cairo_surface_t *surf = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, png_w, png_h);
        cairo_t *cr = cairo_create(surf);
        render_todo(cr, png_w);
        cairo_surface_write_to_png(surf, filename);
        cairo_destroy(cr);
        cairo_surface_destroy(surf);
        g_free(filename);
    }
    gtk_widget_destroy(dialog);
}

int main(int argc, char *argv[]) {
    gtk_init(&argc, &argv);

    calcular_triangulo("Ada Wynn", 12, 11, 1940);

    GtkWidget *win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_title(GTK_WINDOW(win), "El Triángulo Divino");
    gtk_window_set_default_size(GTK_WINDOW(win), 800, 900);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
    gtk_container_add(GTK_CONTAINER(win), vbox);

    GtkWidget *hbox = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
    gtk_container_set_border_width(GTK_CONTAINER(hbox), 8);
    gtk_box_pack_start(GTK_BOX(vbox), hbox, FALSE, FALSE, 0);

    entry_nombre = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_nombre), 20);
    gtk_entry_set_text(GTK_ENTRY(entry_nombre), "Ada Wynn");

    entry_dia = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_dia), 4);
    gtk_entry_set_text(GTK_ENTRY(entry_dia), "12");

    entry_mes = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_mes), 4);
    gtk_entry_set_text(GTK_ENTRY(entry_mes), "11");

    entry_ano = gtk_entry_new();
    gtk_entry_set_width_chars(GTK_ENTRY(entry_ano), 6);
    gtk_entry_set_text(GTK_ENTRY(entry_ano), "1940");

    GtkWidget *btn_calc = gtk_button_new_with_label("Calcular");
    GtkWidget *btn_png  = gtk_button_new_with_label("Guardar PNG");

    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Nombres:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_nombre, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Día:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_dia, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Mes:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_mes, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), gtk_label_new("Año:"), FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), entry_ano, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(hbox), btn_calc, FALSE, FALSE, 4);
    gtk_box_pack_end(GTK_BOX(hbox), btn_png, FALSE, FALSE, 0);

    g_signal_connect(btn_calc,     "clicked",  G_CALLBACK(on_calcular), NULL);
    g_signal_connect(entry_nombre, "activate", G_CALLBACK(on_calcular), NULL);
    g_signal_connect(entry_dia,    "activate", G_CALLBACK(on_calcular), NULL);
    g_signal_connect(entry_mes,    "activate", G_CALLBACK(on_calcular), NULL);
    g_signal_connect(entry_ano,    "activate", G_CALLBACK(on_calcular), NULL);
    g_signal_connect(btn_png,      "clicked",  G_CALLBACK(on_export_png), win);

    GtkWidget *scroll = gtk_scrolled_window_new(NULL, NULL);
    gtk_box_pack_start(GTK_BOX(vbox), scroll, TRUE, TRUE, 0);

    drawing_area = gtk_drawing_area_new();
    gtk_widget_set_size_request(drawing_area, (int)BASE_W, (int)ceil(get_logical_height()));
    g_signal_connect(drawing_area, "draw", G_CALLBACK(on_draw), NULL);
    gtk_container_add(GTK_CONTAINER(scroll), drawing_area);

    gtk_widget_show_all(win);
    gtk_main();
    return 0;
}
