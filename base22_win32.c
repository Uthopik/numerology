#define _WIN32_WINNT 0x0600
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commdlg.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

#define ID_EDIT_DIA  101
#define ID_EDIT_MES  102
#define ID_EDIT_ANO  103
#define ID_BTN_CALC  104
#define ID_BTN_SAVE  105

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
static HWND hEditDia, hEditMes, hEditAno;
static WNDPROC origEditProc;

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

static void fmt_nodo_w(Nodo n, wchar_t *buf, size_t len) {
    if (n.special) {
        _snwprintf(buf, len, L"%d/%d", n.raw, n.val);
    } else {
        _snwprintf(buf, len, L"%d", n.val);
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
    int nr = (a == b) ? abs(22 - c) : abs(a - b - c);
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

    carta.CIS = make_nodo(dia + mes, 1);
    carta.CES = make_nodo(mes + ano, 1);
    carta.PES = make_nodo(carta.CIS.val + carta.CES.val, 1);
    carta.NE  = make_nodo(dia + ano, 1);
    carta.EM  = make_nodo(carta.PES.val + carta.NR.val, 1);
    carta.PM  = make_nodo(carta.PES.val + carta.PP.val, 1);
    carta.DE  = make_nodo(carta.PP.val + carta.NE.val, 1);
    carta.BE  = make_nodo(carta.PP.val + mes, 1);

    carta.CID = make_nodo(abs(dia - mes), 0);
    carta.CED = make_nodo(abs(mes - ano), 0);
    carta.PED = make_nodo(abs(carta.CID.val - carta.CED.val), 0);
    carta.ND  = make_nodo(abs(dia - ano), 0);
    carta.NH  = make_nodo(abs(carta.PED.val - carta.NR.val), 0);
    carta.NED = make_nodo(abs(carta.PED.val - carta.PP.val), 0);
}

/* --- Dibujo GDI (mismas coordenadas y proporciones que la versión Linux) --- */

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

static void draw_line_v(HDC hdc, ViewTransform vt, double x1, double y1, double x2, double y2) {
    MoveToEx(hdc, tx_x(vt, x1), tx_y(vt, y1), NULL);
    LineTo(hdc, tx_x(vt, x2), tx_y(vt, y2));
}

static void draw_text_v(HDC hdc, ViewTransform vt, double x, double y, const wchar_t *txt, int font_px, int bold) {
    int h = -(int)lround(font_px * vt.scale);
    if (h > -8) h = -8;
    HFONT hFont = CreateFontW(
        h, 0, 0, 0,
        bold ? FW_BOLD : FW_NORMAL,
        FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
        CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, L"Sans"
    );
    HFONT oldFont = (HFONT)SelectObject(hdc, hFont);
    SetBkMode(hdc, TRANSPARENT);
    SetTextColor(hdc, RGB(0, 0, 0));

    SIZE sz;
    int len = (int)wcslen(txt);
    GetTextExtentPoint32W(hdc, txt, len, &sz);
    TextOutW(hdc, tx_x(vt, x) - sz.cx / 2, tx_y(vt, y) - sz.cy / 2, txt, len);

    SelectObject(hdc, oldFont);
    DeleteObject(hFont);
}

static void draw_box_v(HDC hdc, ViewTransform vt, double x, double y, double w, double h, const wchar_t *label) {
    Rectangle(hdc,
              tx_x(vt, x - w / 2.0), tx_y(vt, y - h / 2.0),
              tx_x(vt, x + w / 2.0), tx_y(vt, y + h / 2.0));
    draw_text_v(hdc, vt, x, y, label, 12, FALSE);
}

static void draw_small_circles_v(HDC hdc, ViewTransform vt, double x, double y, double dx, double dy, int c1, int c2) {
    wchar_t b1[8], b2[8];
    _snwprintf(b1, 8, L"%d", c1);
    _snwprintf(b2, 8, L"%d", c2);
    double r = 13.0;

    Ellipse(hdc, tx_x(vt, x - dx - r), tx_y(vt, y + dy - r), tx_x(vt, x - dx + r), tx_y(vt, y + dy + r));
    draw_text_v(hdc, vt, x - dx, y + dy, b1, 12, FALSE);

    Ellipse(hdc, tx_x(vt, x + dx - r), tx_y(vt, y + dy - r), tx_x(vt, x + dx + r), tx_y(vt, y + dy + r));
    draw_text_v(hdc, vt, x + dx, y + dy, b2, 12, FALSE);
}

static void draw_circle_v(HDC hdc, ViewTransform vt, double x, double y, double r, Nodo n, const wchar_t *label, BOOL with_small) {
    if (with_small) {
        draw_small_circles_v(hdc, vt, x, y, 25.0, -37.0, n.c1, n.c2);
    }
    Ellipse(hdc, tx_x(vt, x - r), tx_y(vt, y - r), tx_x(vt, x + r), tx_y(vt, y + r));

    wchar_t buf[16];
    fmt_nodo_w(n, buf, 16);
    draw_text_v(hdc, vt, x, y, buf, n.special ? 19 : 24, FALSE);

    if (label && label[0]) {
        draw_box_v(hdc, vt, x, y + r + 14.0, 62.0, 20.0, label);
    }
}

static void draw_diamond_v(HDC hdc, ViewTransform vt, double x, double y, Nodo n, const wchar_t *label, BOOL label_above) {
    draw_small_circles_v(hdc, vt, x, y, 24.0, -34.0, n.c1, n.c2);

    double rx = 46.0, ry = 28.0;
    POINT pts[4] = {
        { tx_x(vt, x),      tx_y(vt, y - ry) },
        { tx_x(vt, x + rx), tx_y(vt, y)      },
        { tx_x(vt, x),      tx_y(vt, y + ry) },
        { tx_x(vt, x - rx), tx_y(vt, y)      }
    };
    Polygon(hdc, pts, 4);

    wchar_t buf[16];
    fmt_nodo_w(n, buf, 16);
    draw_text_v(hdc, vt, x, y, buf, n.special ? 19 : 23, FALSE);

    if (label_above) {
        draw_box_v(hdc, vt, x, y - ry - 32.0, 56.0, 20.0, label);
    } else {
        draw_box_v(hdc, vt, x, y + ry + 14.0, 56.0, 20.0, label);
    }
}

static void draw_tri_down_v(HDC hdc, ViewTransform vt, double x, double y, Nodo n, const wchar_t *label) {
    draw_small_circles_v(hdc, vt, x, y, 24.0, -37.0, n.c1, n.c2);

    double w = 36.0, top = y - 24.0, bot = y + 32.0;
    POINT pts[3] = {
        { tx_x(vt, x - w), tx_y(vt, top) },
        { tx_x(vt, x + w), tx_y(vt, top) },
        { tx_x(vt, x),     tx_y(vt, bot) }
    };
    Polygon(hdc, pts, 3);

    wchar_t buf[16];
    fmt_nodo_w(n, buf, 16);
    draw_text_v(hdc, vt, x, y - 4.0, buf, n.special ? 19 : 24, FALSE);
    draw_box_v(hdc, vt, x, bot + 15.0, 56.0, 20.0, label);
}

static void draw_tri_up_v(HDC hdc, ViewTransform vt, double x, double y, Nodo n, const wchar_t *label) {
    double w = 38.0, top = y - 34.0, bot = y + 24.0;
    POINT pts[3] = {
        { tx_x(vt, x),     tx_y(vt, top) },
        { tx_x(vt, x + w), tx_y(vt, bot) },
        { tx_x(vt, x - w), tx_y(vt, bot) }
    };
    Polygon(hdc, pts, 3);

    wchar_t buf[16];
    fmt_nodo_w(n, buf, 16);
    draw_text_v(hdc, vt, x, y + 7.0, buf, n.special ? 18 : 24, FALSE);
    draw_box_v(hdc, vt, x, bot + 15.0, 56.0, 20.0, label);
}

static void draw_arrow_v(HDC hdc, ViewTransform vt, double x1, double y1, double x2, double y2) {
    draw_line_v(hdc, vt, x1, y1, x2, y2);
    double angle = atan2(y2 - y1, x2 - x1);
    double len = 8.0;
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(BLACK_BRUSH));
    POINT pts[3] = {
        { tx_x(vt, x2), tx_y(vt, y2) },
        { tx_x(vt, x2 - len * cos(angle - 0.45)), tx_y(vt, y2 - len * sin(angle - 0.45)) },
        { tx_x(vt, x2 - len * cos(angle + 0.45)), tx_y(vt, y2 - len * sin(angle + 0.45)) }
    };
    Polygon(hdc, pts, 3);
    SelectObject(hdc, oldBrush);
}

static void render_diagram_gdi(HDC hdc, int width, int height) {
    HBRUSH whiteBrush = CreateSolidBrush(RGB(255, 255, 255));
    RECT full = {0, 0, width, height};
    FillRect(hdc, &full, whiteBrush);
    DeleteObject(whiteBrush);

    double base_w = 755.0, base_h = 980.0;
    double sx = (double)width / base_w;
    double sy = (double)height / base_h;
    double scale = (sx < sy) ? sx : sy;

    ViewTransform vt;
    vt.scale = scale;
    vt.ox = (width - base_w * scale) / 2.0;
    vt.oy = (height - base_h * scale) / 2.0;

    int pen_w = (int)lround(2.0 * scale);
    if (pen_w < 1) pen_w = 1;
    HPEN hPen = CreatePen(PS_SOLID, pen_w, RGB(0, 0, 0));
    HPEN oldPen = (HPEN)SelectObject(hdc, hPen);
    HBRUSH oldBrush = (HBRUSH)SelectObject(hdc, GetStockObject(WHITE_BRUSH));

    draw_text_v(hdc, vt, 375.0, 28.0, L"LA M\u00C1SCARA Y EL ESPEJO", 20, TRUE);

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

    draw_line_v(hdc, vt, x_left, y_top,  x_right, y_top);
    draw_line_v(hdc, vt, x_left, y_bot,  x_right, y_bot);
    draw_line_v(hdc, vt, x_left, y_top,  x_left,  y_bot);
    draw_line_v(hdc, vt, x_right, y_top, x_right, y_bot);

    draw_line_v(hdc, vt, x_de_be, y_s2, x_de_be, y_be);
    draw_line_v(hdc, vt, x_de_be, y_be, x_right, y_base);

    draw_line_v(hdc, vt, x_mid, y_top, x_cis, y_s2);
    draw_line_v(hdc, vt, x_mid, y_top, x_ces, y_s2);
    draw_line_v(hdc, vt, x_cis, y_s2,  x_cis, y_base);
    draw_line_v(hdc, vt, x_cis, y_s2,  x_mid, y_base);
    draw_line_v(hdc, vt, x_ces, y_s2,  x_mid, y_base);
    draw_line_v(hdc, vt, x_ces, y_s2,  x_ces, y_base);

    draw_line_v(hdc, vt, x_mid, y_ne,  x_cis, y_base);
    draw_line_v(hdc, vt, x_mid, y_ne,  x_ces, y_base);
    draw_line_v(hdc, vt, x_mid, y_ne,  505.0, 355.0);
    draw_line_v(hdc, vt, 505.0, 355.0, x_de_be, y_s2);

    draw_line_v(hdc, vt, x_mid, y_base, x_de_be, y_be);

    draw_line_v(hdc, vt, x_mid, y_nd, x_cis, y_base);
    draw_line_v(hdc, vt, x_mid, y_nd, x_ces, y_base);

    draw_line_v(hdc, vt, x_cis, y_base, x_cis, y_d2);
    draw_line_v(hdc, vt, x_mid, y_base, x_cis, y_d2);
    draw_line_v(hdc, vt, x_mid, y_base, x_ces, y_d2);
    draw_line_v(hdc, vt, x_ces, y_base, x_ces, y_d2);
    draw_line_v(hdc, vt, x_cis, y_d2,   x_mid, y_bot);
    draw_line_v(hdc, vt, x_ces, y_d2,   x_mid, y_bot);

    draw_box_v(hdc, vt, 152.0, 432.0, 68.0, 22.0, L"Madre");
    draw_arrow_v(hdc, vt, 196.0, 432.0, 196.0, 488.0);

    draw_box_v(hdc, vt, 502.0, 432.0, 68.0, 22.0, L"Padre");
    draw_arrow_v(hdc, vt, 458.0, 432.0, 458.0, 488.0);

    draw_box_v(hdc, vt, x_mid, 405.0, 56.0, 22.0, L"YO");
    draw_line_v(hdc, vt, x_mid - 16.0, 416.0, x_mid, 458.0);
    draw_line_v(hdc, vt, x_mid, 458.0, x_mid + 16.0, 416.0);
    draw_arrow_v(hdc, vt, x_mid, 416.0, x_mid, 488.0);

    draw_circle_v(hdc, vt, x_left,  y_top, 32.0, carta.EM,  L"E.M",    TRUE);
    draw_circle_v(hdc, vt, x_mid,   y_top, 32.0, carta.PES, L"P.E.S.", TRUE);
    draw_circle_v(hdc, vt, x_right, y_top, 32.0, carta.PM,  L"P.M",    TRUE);

    draw_circle_v(hdc, vt, x_cis,   y_s2,  32.0, carta.CIS, L"C.I.S.", TRUE);
    draw_circle_v(hdc, vt, x_ces,   y_s2,  32.0, carta.CES, L"C.E.S.", TRUE);
    draw_circle_v(hdc, vt, x_de_be, y_s2,  32.0, carta.DE,  L"D.E.",   TRUE);

    draw_diamond_v(hdc, vt, x_mid,  y_ne,  carta.NE, L"N.E.", TRUE);
    draw_circle_v(hdc, vt, x_de_be, y_be,  32.0, carta.BE,  L"B.E.",   TRUE);

    draw_tri_down_v(hdc, vt, x_left, y_base, carta.NR, L"N.R.");
    draw_circle_v(hdc, vt, x_cis, y_base, 32.0, carta.DIA, L"DIA", FALSE);
    draw_circle_v(hdc, vt, x_mid, y_base, 32.0, carta.MES, L"MES", FALSE);
    draw_circle_v(hdc, vt, x_ces, y_base, 32.0, carta.ANO, L"A\u00D1O", FALSE);
    draw_tri_up_v(hdc, vt, x_right, y_base, carta.PP, L"P.P.");

    draw_diamond_v(hdc, vt, x_mid, y_nd, carta.ND, L"N.D.", FALSE);

    draw_circle_v(hdc, vt, x_cis, y_d2, 32.0, carta.CID, L"C.I.D.", TRUE);
    draw_circle_v(hdc, vt, x_ces, y_d2, 32.0, carta.CED, L"C.E.D.", TRUE);

    draw_circle_v(hdc, vt, x_left,  y_bot, 32.0, carta.NH,  L"N.H.",   TRUE);
    draw_circle_v(hdc, vt, x_mid,   y_bot, 32.0, carta.PED, L"P.E.D.", TRUE);
    draw_circle_v(hdc, vt, x_right, y_bot, 32.0, carta.NED, L"N.E.D.", TRUE);

    SelectObject(hdc, oldBrush);
    SelectObject(hdc, oldPen);
    DeleteObject(hPen);
}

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
    int w = 1130, h = 1470;
    HDC screenDC = GetDC(hwnd);
    HDC memDC = CreateCompatibleDC(screenDC);

    BITMAPINFO bmi;
    ZeroMemory(&bmi, sizeof(bmi));
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = w;
    bmi.bmiHeader.biHeight = -h; // Top-down: fila 0 arriba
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

    // Cada fila PNG tiene 1 byte de filtro (0) + w * 3 bytes RGB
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
        *dst++ = 0; // Filtro None
        for (int x = 0; x < w; x++) {
            dst[x * 3 + 0] = src[x * 3 + 2]; // R
            dst[x * 3 + 1] = src[x * 3 + 1]; // G
            dst[x * 3 + 2] = src[x * 3 + 0]; // B
        }
    }

    // Empaquetar en flujo zlib con bloques Deflate no comprimidos (máx. 65535 bytes por bloque)
    size_t max_blocks = (raw_len / 65535u) + 2u;
    size_t zcap = 2u + max_blocks * 5u + raw_len + 4u;
    uint8_t *zbuf = (uint8_t *)malloc(zcap);
    BOOL ok = FALSE;

    if (zbuf) {
        size_t zp = 0;
        zbuf[zp++] = 0x78u; // CMF: Deflate, ventana 32K
        zbuf[zp++] = 0x01u; // FLG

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
            ihdr[8]  = 8; // Bit depth
            ihdr[9]  = 2; // Color type: RGB
            ihdr[10] = 0; // Compression
            ihdr[11] = 0; // Filter
            ihdr[12] = 0; // Interlace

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
    wchar_t filePath[MAX_PATH] = L"carta_base22.png";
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

static void actualizar_desde_controles(HWND hwnd) {
    wchar_t sd[64] = {0}, sm[32] = {0}, sy[32] = {0};
    GetWindowTextW(hEditDia, sd, 64);
    GetWindowTextW(hEditMes, sm, 32);
    GetWindowTextW(hEditAno, sy, 32);

    int d = _wtoi(sd);
    int m = _wtoi(sm);
    int y = _wtoi(sy);

    if (wcschr(sd, L'/') || wcschr(sd, L'-')) {
        if (swscanf(sd, L"%d/%d/%d", &d, &m, &y) == 3 ||
            swscanf(sd, L"%d-%d-%d", &d, &m, &y) == 3) {
            wchar_t b[16];
            _snwprintf(b, 16, L"%d", d); SetWindowTextW(hEditDia, b);
            _snwprintf(b, 16, L"%d", m); SetWindowTextW(hEditMes, b);
            _snwprintf(b, 16, L"%d", y); SetWindowTextW(hEditAno, b);
        }
    }

    if (d <= 0) d = 1;
    if (m <= 0) m = 1;
    if (y <= 0) y = 1;

    calcular_carta(d, m, y);
    InvalidateRect(hwnd, NULL, FALSE);
}

static LRESULT CALLBACK EditSubclassProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == WM_KEYDOWN && wParam == VK_RETURN) {
        actualizar_desde_controles(GetParent(hwnd));
        return 0;
    }
    return CallWindowProcW(origEditProc, hwnd, msg, wParam, lParam);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            CreateWindowW(L"STATIC", L"D\u00EDa:", WS_CHILD | WS_VISIBLE,
                          12, 14, 34, 20, hwnd, NULL, NULL, NULL);
            hEditDia = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"26",
                                     WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     48, 12, 92, 24, hwnd, (HMENU)ID_EDIT_DIA, NULL, NULL);

            CreateWindowW(L"STATIC", L"Mes:", WS_CHILD | WS_VISIBLE,
                          148, 14, 34, 20, hwnd, NULL, NULL, NULL);
            hEditMes = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"3",
                                     WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     184, 12, 48, 24, hwnd, (HMENU)ID_EDIT_MES, NULL, NULL);

            CreateWindowW(L"STATIC", L"A\u00F1o:", WS_CHILD | WS_VISIBLE,
                          240, 14, 34, 20, hwnd, NULL, NULL, NULL);
            hEditAno = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1975",
                                     WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL,
                                     276, 12, 68, 24, hwnd, (HMENU)ID_EDIT_ANO, NULL, NULL);

            origEditProc = (WNDPROC)SetWindowLongPtrW(hEditDia, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
            SetWindowLongPtrW(hEditMes, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);
            SetWindowLongPtrW(hEditAno, GWLP_WNDPROC, (LONG_PTR)EditSubclassProc);

            CreateWindowW(L"BUTTON", L"Calcular",
                          WS_CHILD | WS_VISIBLE | BS_DEFPUSHBUTTON,
                          356, 11, 88, 26, hwnd, (HMENU)ID_BTN_CALC, NULL, NULL);

            CreateWindowW(L"BUTTON", L"Guardar PNG",
                          WS_CHILD | WS_VISIBLE,
                          454, 11, 106, 26, hwnd, (HMENU)ID_BTN_SAVE, NULL, NULL);
            break;
        }
        case WM_COMMAND: {
            int id = LOWORD(wParam);
            if (id == ID_BTN_CALC) {
                actualizar_desde_controles(hwnd);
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

    calcular_carta(26, 3, 1975);

    WNDCLASSW wc;
    ZeroMemory(&wc, sizeof(wc));
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInstance;
    wc.lpszClassName = L"Base22MascaraEspejo";
    wc.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wc.hCursor       = LoadCursorW(NULL, IDC_ARROW);

    if (!RegisterClassW(&wc)) {
        return 1;
    }

    HWND hwnd = CreateWindowExW(
        0,
        wc.lpszClassName,
        L"Numerolog\u00EDa Base 22 - La M\u00E1scara y el Espejo",
        WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_USEDEFAULT, 720, 940,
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
