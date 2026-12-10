#define _WIN32_WINNT 0x0600
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commdlg.h>
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ID_EDIT_NOMBRE 201
#define ID_BTN_CALC    202
#define ID_BTN_SAVE    203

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
static HWND hEditNombre;
static WNDPROC origEditProc;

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

/* Convierte UTF-8 o wchar_t a letras ASCII mayúsculas sin tilde (Á->A, É->E, Í->I, Ó->O, Ú->U, Ü->U, Ñ->N) */
static void extraer_letras_limpias_w(const wchar_t *input, char *out_letras, size_t max_len) {
    size_t idx = 0;
    if (!input) {
        out_letras[0] = '\0';
        return;
    }

    for (size_t i = 0; input[i] != L'\0' && idx + 1 < max_len; i++) {
        wchar_t wc = input[i];
        if (wc < 128) {
            char c = (char)toupper((unsigned char)wc);
            if (c >= 'A' && c <= 'Z') {
                out_letras[idx++] = c;
            }
        } else {
            char mapped = 0;
            switch (wc) {
                case 0x00C1: case 0x00E1: mapped = 'A'; break; // Á, á
                case 0x00C9: case 0x00E9: mapped = 'E'; break; // É, é
                case 0x00CD: case 0x00ED: mapped = 'I'; break; // Í, í
                case 0x00D3: case 0x00F3: mapped = 'O'; break; // Ó, ó
                case 0x00DA: case 0x00FA:
                case 0x00DC: case 0x00FC: mapped = 'U'; break; // Ú, ú, Ü, ü
                case 0x00D1: case 0x00F1: mapped = 'N'; break; // Ñ, ñ
                default: mapped = 0; break;
            }
            if (mapped) {
                out_letras[idx++] = mapped;
            }
        }
    }
    out_letras[idx] = '\0';
}

static void calcular_base9_w(const wchar_t *nombre_raw) {
    memset(&carta, 0, sizeof(carta));

    for (int i = 0; i < 26; i++) {
        char ch = (char)('A' + i);
        carta.letras[i].letra = ch;
        carta.letras[i].valor = valor_base9_char(ch);
        carta.letras[i].cuenta = 0;
    }

    char limpio[512];
    extraer_letras_limpias_w(nombre_raw, limpio, sizeof(limpio));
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

/* --- Dibujo Win32 GDI --- */

typedef struct {
    double scale;
    double ox;
    double oy;
} ViewTransform;

static int tx_x(ViewTransform vt, double x) {
    return (int)lround(vt.ox + x * vt.scale);
}

static int tx_y(ViewTransform vt, double y) {
    return (int)lround(vt.oy + y * vt.scale);
}

static int tx_w(ViewTransform vt, double w) {
    int iw = (int)lround(w * vt.scale);
    return (iw < 1) ? 1 : iw;
}

static void draw_box_gdi(HDC hdc, ViewTransform vt,
                         double x, double y, double w, double h,
                         const wchar_t *txt, int font_px, BOOL bold,
                         COLORREF bg_color, COLORREF fg_color, BOOL align_right) {
    int left = tx_x(vt, x);
    int top  = tx_y(vt, y);
    int right = tx_x(vt, x + w);
    int bottom = tx_y(vt, y + h);

    HBRUSH hBrush = CreateSolidBrush(bg_color);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, hBrush);
    Rectangle(hdc, left, top, right, bottom);
    SelectObject(hdc, oldBrush);
    DeleteObject(hBrush);

    if (txt && txt[0] != L'\0') {
        int fh = -(int)lround(font_px * vt.scale);
        if (fh > -8) fh = -8;
        HFONT hFont = CreateFontW(
            fh, 0, 0, 0,
            bold ? FW_BOLD : FW_NORMAL,
            FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
            CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Sans"
        );
        HFONT oldFont = (HFONT)SelectObject(hdc, hFont);
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, fg_color);

        SIZE sz;
        int len = (int)wcslen(txt);
        GetTextExtentPoint32W(hdc, txt, len, &sz);

        int pad = tx_w(vt, 6.0);
        int tx;
        if (align_right) {
            tx = right - sz.cx - pad;
        } else {
            tx = left + ((right - left) - sz.cx) / 2;
        }
        int ty = top + ((bottom - top) - sz.cy) / 2;

        TextOutW(hdc, tx, ty, txt, len);
        SelectObject(hdc, oldFont);
        DeleteObject(hFont);
    }
}

static void render_diagram_gdi(HDC hdc, int width, int height) {
    HBRUSH whiteBrush = CreateSolidBrush(RGB(255, 255, 255));
    RECT full = {0, 0, width, height};
    FillRect(hdc, &full, whiteBrush);
    DeleteObject(whiteBrush);

    double base_w = 820.0, base_h = 1140.0;
    double sx = (double)width / base_w;
    double sy = (double)height / base_h;
    double scale = (sx < sy) ? sx : sy;

    ViewTransform vt;
    vt.scale = scale;
    vt.ox = (width - base_w * scale) / 2.0;
    vt.oy = (height - base_h * scale) / 2.0;

    int pen_w = (int)lround(1.0 * scale);
    if (pen_w < 1) pen_w = 1;
    HPEN hPen = CreatePen(PS_SOLID, pen_w, RGB(38, 38, 38));
    HPEN oldPen = (HPEN)SelectObject(hdc, hPen);

    COLORREF c_white   = RGB(255, 255, 255);
    COLORREF c_black   = RGB(0, 0, 0);
    COLORREF c_green   = RGB(204, 245, 199);
    COLORREF c_red     = RGB(235, 15, 10);
    COLORREF c_blue    = RGB(5, 184, 250);
    COLORREF c_orange  = RGB(250, 158, 5);
    COLORREF c_cream   = RGB(255, 245, 209);
    COLORREF c_yellow  = RGB(252, 245, 143);
    COLORREF c_ev_bg   = RGB(250, 115, 10);

    // Título "Inclusión"
    draw_box_gdi(hdc, vt, 310.0, 10.0, 200.0, 32.0,
                 L"Inclusi\u00F3n", 20, TRUE, c_white, c_black, FALSE);

    const wchar_t *grid_letters[3][3][3] = {
        { {L"A", L"J", L"S"}, {L"B", L"T", L"K"}, {L"C", L"U", L"L"} },
        { {L"D", L"M", L"V"}, {L"E", L"W", L"N"}, {L"F", L"O", L"X"} },
        { {L"G", L"P", L"Y"}, {L"H", L"Q", L"Z"}, {L"I", L"R", L""}  }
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
                const wchar_t *ch_s = grid_letters[band][c][r];
                int gnum = grid_nums[band][c][r];

                wchar_t lbl[32] = L"";
                wchar_t cnt_s[16] = L"";
                if (ch_s[0] != L'\0') {
                    _snwprintf(lbl, 32, L"%d- %ls", gnum, ch_s);
                    int idx = (int)(ch_s[0] - L'A');
                    _snwprintf(cnt_s, 16, L"%d", carta.letras[idx].cuenta);
                }

                draw_box_gdi(hdc, vt, bx, by, col_w * 0.72, row_h,
                             lbl, 12, FALSE, c_white, c_black, FALSE);
                draw_box_gdi(hdc, vt, bx + col_w * 0.72, by, col_w * 0.28, row_h,
                             cnt_s, 12, FALSE, c_white, c_black, TRUE);
            }
        }
        cur_y += 3.0 * row_h;

        // Fila resumen: Total grupo (verde claro) + Porcentaje según rango de cada casa
        for (int c = 0; c < 3; c++) {
            double bx = start_x + c * col_w;
            int g = band * 3 + c + 1;
            int tot = carta.grupo_total[g];
            double pct = carta.grupo_pct[g];

            wchar_t tot_buf[16];
            _snwprintf(tot_buf, 16, L"%d", tot);
            draw_box_gdi(hdc, vt, bx, cur_y, col_w * 0.42, sum_h,
                         tot_buf, 16, TRUE, c_green, c_black, FALSE);

            wchar_t pct_buf[32];
            _snwprintf(pct_buf, 32, L"%.2f %%", pct);
            for (wchar_t *p = pct_buf; *p; p++) {
                if (*p == L'.') *p = L',';
            }

            COLORREF p_bg = c_white;
            COLORREF p_fg = c_black;
            if (pct > pct_max_range[g]) {
                p_bg = c_red;
                p_fg = c_white;
            } else if (pct < pct_min_range[g]) {
                p_bg = c_blue;
                p_fg = c_black;
            }

            draw_box_gdi(hdc, vt, bx + col_w * 0.42, cur_y, col_w * 0.58, sum_h,
                         pct_buf, 13, TRUE, p_bg, p_fg, FALSE);
        }
        cur_y += sum_h;
    }

    // --- Tabla 1: Casas 1..9 (Base C., 3 filas '-', Puentes, Evolución) ---
    double t1_y = cur_y + 18.0;
    double lbl_w = 88.0;
    double cell_w = 640.0 / 9.0;
    double t_row_h = 23.0;

    draw_box_gdi(hdc, vt, start_x, t1_y, lbl_w, t_row_h,
                 L"Casas", 12, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", k);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, t1_y, cell_w, t_row_h,
                     b, 12, TRUE, c_orange, c_black, FALSE);
    }

    double y_bc = t1_y + t_row_h;
    draw_box_gdi(hdc, vt, start_x, y_bc, lbl_w, t_row_h,
                 L"Base C.", 11, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", carta.base_c[k]);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, y_bc, cell_w, t_row_h,
                     b, 13, TRUE, c_cream, c_black, FALSE);
    }

    for (int r = 0; r < 3; r++) {
        double ry = y_bc + (r + 1) * t_row_h;
        draw_box_gdi(hdc, vt, start_x, ry, lbl_w, t_row_h,
                     L"-", 12, TRUE, c_orange, c_black, FALSE);
        for (int k = 1; k <= 9; k++) {
            wchar_t b[8];
            _snwprintf(b, 8, L"%d", carta.bc_sub[r][k]);
            draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, ry, cell_w, t_row_h,
                         b, 12, TRUE, c_green, c_black, FALSE);
        }
    }

    double y_pu = y_bc + 4.0 * t_row_h;
    draw_box_gdi(hdc, vt, start_x, y_pu, lbl_w, t_row_h,
                 L"Puentes", 11, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", carta.puentes[k]);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, y_pu, cell_w, t_row_h,
                     b, 12, TRUE, c_yellow, c_black, FALSE);
    }

    double y_ev = y_pu + t_row_h;
    draw_box_gdi(hdc, vt, start_x, y_ev, lbl_w, t_row_h,
                 L"Evoluci\u00F3n", 11, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", carta.evolucion[k]);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, y_ev, cell_w, t_row_h,
                     b, 12, TRUE, c_ev_bg, c_black, FALSE);
    }

    // --- Tabla 2: Casas 1..9 (Base I. + 3 filas '-') ---
    double t2_y = y_ev + t_row_h + 18.0;
    draw_box_gdi(hdc, vt, start_x, t2_y, lbl_w, t_row_h,
                 L"Casas", 12, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", k);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, t2_y, cell_w, t_row_h,
                     b, 12, TRUE, c_orange, c_black, FALSE);
    }

    double y_bi = t2_y + t_row_h;
    draw_box_gdi(hdc, vt, start_x, y_bi, lbl_w, t_row_h,
                 L"Base I.", 11, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", carta.base_i[k]);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, y_bi, cell_w, t_row_h,
                     b, 13, TRUE, c_cream, c_black, FALSE);
    }

    for (int r = 0; r < 3; r++) {
        double ry = y_bi + (r + 1) * t_row_h;
        draw_box_gdi(hdc, vt, start_x, ry, lbl_w, t_row_h,
                     L"-", 12, TRUE, c_orange, c_black, FALSE);
        for (int k = 1; k <= 9; k++) {
            wchar_t b[8];
            _snwprintf(b, 8, L"%d", carta.bi_sub[r][k]);
            draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, ry, cell_w, t_row_h,
                         b, 12, TRUE, c_green, c_black, FALSE);
        }
    }

    // --- Tabla 3: Casas 1..9 (Evolución + 3 filas '-') ---
    double t3_y = y_bi + 4.0 * t_row_h + 18.0;
    draw_box_gdi(hdc, vt, start_x, t3_y, lbl_w, t_row_h,
                 L"Casas", 12, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", k);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, t3_y, cell_w, t_row_h,
                     b, 12, TRUE, c_orange, c_black, FALSE);
    }

    double y_ev2 = t3_y + t_row_h;
    draw_box_gdi(hdc, vt, start_x, y_ev2, lbl_w, t_row_h,
                 L"Evoluci\u00F3n", 11, TRUE, c_orange, c_black, FALSE);
    for (int k = 1; k <= 9; k++) {
        wchar_t b[8];
        _snwprintf(b, 8, L"%d", carta.evolucion[k]);
        draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, y_ev2, cell_w, t_row_h,
                     b, 13, TRUE, c_ev_bg, c_white, FALSE);
    }

    for (int r = 0; r < 3; r++) {
        double ry = y_ev2 + (r + 1) * t_row_h;
        draw_box_gdi(hdc, vt, start_x, ry, lbl_w, t_row_h,
                     L"-", 12, TRUE, c_orange, c_black, FALSE);
        for (int k = 1; k <= 9; k++) {
            wchar_t b[8];
            _snwprintf(b, 8, L"%d", carta.ev_sub[r][k]);
            draw_box_gdi(hdc, vt, start_x + lbl_w + (k - 1) * cell_w, ry, cell_w, t_row_h,
                         b, 12, TRUE, c_green, c_black, FALSE);
        }
    }

    SelectObject(hdc, oldPen);
    DeleteObject(hPen);
}

/* --- Exportación directa a PNG sin librerías externas --- */

static uint32_t crc32_buf(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFFu;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int b = 0; b < 8; b++) {
            uint32_t mask = -(crc & 1u);
            crc = (crc >> 1) ^ (0xEDB88320u & mask);
        }
    }
    return ~crc;
}

static uint32_t adler32_buf(const uint8_t *data, size_t len) {
    uint32_t s1 = 1u, s2 = 0u;
    for (size_t i = 0; i < len; i++) {
        s1 = (s1 + data[i]) % 65521u;
        s2 = (s2 + s1) % 65521u;
    }
    return (s2 << 16) | s1;
}

static void write_u32_be(FILE *fp, uint32_t v) {
    uint8_t b[4] = {
        (uint8_t)((v >> 24) & 0xFFu),
        (uint8_t)((v >> 16) & 0xFFu),
        (uint8_t)((v >> 8)  & 0xFFu),
        (uint8_t)(v & 0xFFu)
    };
    fwrite(b, 1, 4, fp);
}

static void write_png_chunk(FILE *fp, const char type[4], const uint8_t *data, uint32_t len) {
    write_u32_be(fp, len);
    fwrite(type, 1, 4, fp);
    if (len > 0 && data) {
        fwrite(data, 1, len, fp);
    }

    size_t crc_len = 4u + (size_t)len;
    uint8_t *buf = (uint8_t *)malloc(crc_len);
    if (!buf) return;
    memcpy(buf, type, 4);
    if (len > 0 && data) {
        memcpy(buf + 4, data, len);
    }
    write_u32_be(fp, crc32_buf(buf, crc_len));
    free(buf);
}

static BOOL save_diagram_png(HWND hwnd, const wchar_t *path) {
    int w = 1260, h = 1710;
    HDC screenDC = GetDC(hwnd);
    HDC memDC = CreateCompatibleDC(screenDC);

    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // Top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 24;
    bmi.bmiHeader.biCompression = BI_RGB;

    uint8_t *bits = NULL;
    HBITMAP hBmp = CreateDIBSection(screenDC, &bmi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!hBmp || !bits) {
        if (hBmp) DeleteObject(hBmp);
        DeleteDC(memDC);
        ReleaseDC(hwnd, screenDC);
        return FALSE;
    }

    HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, hBmp);
    render_diagram_gdi(memDC, w, h);

    size_t row_bytes = (size_t)w * 3u;
    size_t raw_len = (size_t)h * (1u + row_bytes);
    uint8_t *raw = (uint8_t *)malloc(raw_len);
    if (!raw) {
        SelectObject(memDC, oldBmp);
        DeleteObject(hBmp);
        DeleteDC(memDC);
        ReleaseDC(hwnd, screenDC);
        return FALSE;
    }

    DWORD dib_stride = (((DWORD)w * 24u + 31u) / 32u) * 4u;
    for (int y = 0; y < h; y++) {
        uint8_t *dst = raw + (size_t)y * (1u + row_bytes);
        const uint8_t *src = bits + (size_t)y * dib_stride;
        *dst++ = 0;
        for (int x = 0; x < w; x++) {
            dst[x * 3 + 0] = src[x * 3 + 2]; // R
            dst[x * 3 + 1] = src[x * 3 + 1]; // G
            dst[x * 3 + 2] = src[x * 3 + 0]; // B
        }
    }

    size_t max_blocks = (raw_len / 65535u) + 2u;
    size_t zcap = 2u + max_blocks * 5u + raw_len + 4u;
    uint8_t *zbuf = (uint8_t *)malloc(zcap);
    BOOL ok = FALSE;

    if (zbuf) {
        size_t zp = 0;
        zbuf[zp++] = 0x78u;
        zbuf[zp++] = 0x01u;

        size_t pos = 0;
        while (pos < raw_len) {
            size_t chunk = raw_len - pos;
            if (chunk > 65535u) chunk = 65535u;
            int is_final = (pos + chunk >= raw_len) ? 1 : 0;

            zbuf[zp++] = is_final ? 0x01u : 0x00u;
            uint16_t len16 = (uint16_t)chunk;
            uint16_t nlen16 = (uint16_t)~len16;
            zbuf[zp++] = (uint8_t)(len16 & 0xFFu);
            zbuf[zp++] = (uint8_t)((len16 >> 8) & 0xFFu);
            zbuf[zp++] = (uint8_t)(nlen16 & 0xFFu);
            zbuf[zp++] = (uint8_t)((nlen16 >> 8) & 0xFFu);

            memcpy(zbuf + zp, raw + pos, chunk);
            zp += chunk;
            pos += chunk;
        }

        uint32_t adler = adler32_buf(raw, raw_len);
        zbuf[zp++] = (uint8_t)((adler >> 24) & 0xFFu);
        zbuf[zp++] = (uint8_t)((adler >> 16) & 0xFFu);
        zbuf[zp++] = (uint8_t)((adler >> 8)  & 0xFFu);
        zbuf[zp++] = (uint8_t)(adler & 0xFFu);

        FILE *fp = _wfopen(path, L"wb");
        if (fp) {
            static const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
            fwrite(sig, 1, 8, fp);

            uint8_t ihdr[13];
            ihdr[0]  = (uint8_t)((w >> 24) & 0xFFu);
            ihdr[1]  = (uint8_t)((w >> 16) & 0xFFu);
            ihdr[2]  = (uint8_t)((w >> 8)  & 0xFFu);
            ihdr[3]  = (uint8_t)(w & 0xFFu);
            ihdr[4]  = (uint8_t)((h >> 24) & 0xFFu);
            ihdr[5]  = (uint8_t)((h >> 16) & 0xFFu);
            ihdr[6]  = (uint8_t)((h >> 8)  & 0xFFu);
            ihdr[7]  = (uint8_t)(h & 0xFFu);
            ihdr[8]  = 8;
            ihdr[9]  = 2;
            ihdr[10] = 0;
            ihdr[11] = 0;
            ihdr[12] = 0;

            write_png_chunk(fp, "IHDR", ihdr, 13u);
            write_png_chunk(fp, "IDAT", zbuf, (uint32_t)zp);
            write_png_chunk(fp, "IEND", NULL, 0u);
            fclose(fp);
            ok = TRUE;
        }
        free(zbuf);
    }

    free(raw);
    SelectObject(memDC, oldBmp);
    DeleteObject(hBmp);
    DeleteDC(memDC);
    ReleaseDC(hwnd, screenDC);
    return ok;
}

static void on_save_png_clicked(HWND hwnd) {
    wchar_t filePath[MAX_PATH] = L"base9_inclusion.png";
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Imagen PNG (*.png)\0*.png\0Todos los archivos (*.*)\0*.*\0";
    ofn.lpstrFile = filePath;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"png";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (GetSaveFileNameW(&ofn)) {
        save_diagram_png(hwnd, filePath);
    }
}

static void actualizar_desde_nombre(HWND hwnd) {
    wchar_t buf[512] = {0};
    GetWindowTextW(hEditNombre, buf, 512);
    calcular_base9_w(buf);
    InvalidateRect(hwnd, NULL, FALSE);
}

static LRESULT CALLBACK EditNombreProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
        actualizar_desde_nombre(GetParent(hwnd));
        return 0;
    }
    return CallWindowProcW(origEditProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            CreateWindowW(L"STATIC", L"Nombre:", WS_CHILD | WS_VISIBLE,
                          12, 14, 62, 20, hwnd, NULL, NULL, NULL);
            hEditNombre = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT",
                                       L"John Smith",
                                       WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                       78, 12, 390, 24, hwnd, (HMENU)ID_EDIT_NOMBRE, NULL, NULL);

            origEditProc = (WNDPROC)SetWindowLongPtrW(hEditNombre, GWLP_WNDPROC, (LONG_PTR)EditNombreProc);

            CreateWindowW(L"BUTTON", L"Calcular",
                          WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                          478, 11, 90, 26, hwnd, (HMENU)ID_BTN_CALC, NULL, NULL);

            CreateWindowW(L"BUTTON", L"Guardar PNG",
                          WS_CHILD | WS_VISIBLE,
                          576, 11, 108, 26, hwnd, (HMENU)ID_BTN_SAVE, NULL, NULL);
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_CALC) {
                actualizar_desde_nombre(hwnd);
            } else if (id == ID_BTN_SAVE) {
                on_save_png_clicked(hwnd);
            }
            break;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);

            int top_bar = 46;
            int draw_h = rc.bottom - top_bar;
            if (draw_h < 100) draw_h = 100;

            HDC memDC = CreateCompatibleDC(hdc);
            HBITMAP memBmp = CreateCompatibleBitmap(hdc, rc.right, draw_h);
            HBITMAP oldBmp = (HBITMAP)SelectObject(memDC, memBmp);

            render_diagram_gdi(memDC, rc.right, draw_h);
            BitBlt(hdc, 0, top_bar, rc.right, draw_h, memDC, 0, 0, SRCCOPY);

            SelectObject(memDC, oldBmp);
            DeleteObject(memBmp);
            DeleteDC(memDC);

            EndPaint(hwnd, &ps);
            break;
        }
        case WM_SIZE: {
            InvalidateRect(hwnd, NULL, FALSE);
            break;
        }
        case WM_DESTROY: {
            PostQuitMessage(0);
            break;
        }
        default:
            return DefWindowProcW(hwnd, msg, wParam, lParam);
    }
    return 0;
}

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPWSTR lpCmdLine, int nCmdShow) {
    (void)hPrevInstance;
    (void)lpCmdLine;

    calcular_base9_w(L"John Smith");

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = L"Base9InclusionWin32";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);

    if (!RegisterClassW(&wc)) {
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"Numerolog\u00EDa Base 9 - Inclusi\u00F3n, Base C., Base I. y Evoluci\u00F3n",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 840, 1040,
        NULL, NULL, hInstance, NULL
    );

    if (!hwnd) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg;
    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return (int)msg.wParam;
}

int WINAPI WinMain(HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow) {
    (void)lpCmdLine;
    return wWinMain(hInstance, hPrevInstance, GetCommandLineW(), nCmdShow);
}
