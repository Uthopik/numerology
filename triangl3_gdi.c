#define UNICODE
#define _UNICODE
#include <windows.h>
#include <commdlg.h>
#include <gdiplus.h>
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define IDI_ICON1 101

typedef struct {
    char ch;
    int raw;
    int red;
    int mark_x;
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
    LetraLinea lineas[9];
    ExpRow mayor[54];
    int n_mayor;
    ExpRow menor[18];
    int n_menor;
} TrianguloDivino;

static TrianguloDivino td;
static HWND hEditNom, hEditDia, hEditMes, hEditAno, hCanvas;
static int g_scroll_y = 0;

static const int BASE_W = 760;
static const int TABLE_Y = 695;
static const int H_TOP = 42;
static const int H_SUB = 28;
static const int H_ROW = 24;
static const int EDAD_INI[9] = { 0,  9, 18, 27, 36, 45, 54, 63, 72};
static const int EDAD_FIN[9] = { 9, 18, 27, 36, 45, 54, 63, 72, 81};

static int get_encoder_clsid(const WCHAR *format, CLSID *pClsid) {
    UINT num = 0, size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) return -1;
    Gdiplus::ImageCodecInfo *pCodecInfo = (Gdiplus::ImageCodecInfo *)malloc(size);
    if (!pCodecInfo) return -1;
    Gdiplus::GetImageEncoders(num, size, pCodecInfo);
    for (UINT j = 0; j < num; ++j) {
        if (wcscmp(pCodecInfo[j].MimeType, format) == 0) {
            *pClsid = pCodecInfo[j].Clsid;
            free(pCodecInfo);
            return (int)j;
        }
    }
    free(pCodecInfo);
    return -1;
}

static int get_content_h(void) {
    int max_rows = td.n_mayor > td.n_menor ? td.n_mayor : td.n_menor;
    if (max_rows < 1) max_rows = 54;
    return TABLE_Y + H_TOP + H_SUB + max_rows * H_ROW + 24;
}

static int sum_digits(int n) {
    int s = 0;
    n = abs(n);
    while (n > 0) { s += n % 10; n /= 10; }
    return s;
}

static int reduce_to_single(int n) {
    n = abs(n);
    if (n == 0) return 0;
    while (n > 9) n = sum_digits(n);
    return n;
}

static NumTri make_num(int raw, int preserve_master) {
    NumTri res = { abs(raw), 0, abs(raw), 0 };
    if (preserve_master && (res.raw == 11 || res.raw == 22 || res.raw == 33)) {
        res.is_master = 1;
        res.red = reduce_to_single(res.raw);
        return res;
    }
    if (res.raw > 9) {
        int s1 = sum_digits(res.raw);
        if (preserve_master && (s1 == 11 || s1 == 22 || s1 == 33)) {
            res.is_master = 1;
            res.mid = s1;
            res.red = reduce_to_single(s1);
            return res;
        }
        if (s1 > 9) { res.mid = s1; res.red = reduce_to_single(s1); }
        else { res.red = s1; }
    }
    return res;
}

static void fmt_num(NumTri n, char *buf, size_t len) {
    if (n.raw <= 9) snprintf(buf, len, "%d", n.raw);
    else if (n.is_master && (n.raw == 11 || n.raw == 22 || n.raw == 33)) snprintf(buf, len, "%d", n.raw);
    else if (n.is_master && n.mid > 0) snprintf(buf, len, "%d/%d", n.raw, n.mid);
    else if (n.mid > 0) snprintf(buf, len, "%d/%d/%d", n.raw, n.mid, n.red);
    else snprintf(buf, len, "%d/%d", n.raw, n.red);
}

static void fmt_exp(NumTri n, char *buf, size_t len) {
    if (n.raw <= 9) snprintf(buf, len, "%d", n.raw);
    else if (n.mid > 0) snprintf(buf, len, "%d/%d/%d", n.raw, n.mid, n.red);
    else snprintf(buf, len, "%d/%d/%d", n.raw, n.red, n.red);
}

static void fmt_letra(LetraLinea l, char *buf, size_t len) {
    if (l.raw <= 9) snprintf(buf, len, "%c=%d", l.ch, l.raw);
    else snprintf(buf, len, "%c=%d/%d", l.ch, l.raw, l.red);
}

static void limpiar_nombre(const char *src, char *dst, size_t dst_len) {
    size_t j = 0;
    for (size_t i = 0; src[i] != '\0' && j + 1 < dst_len; i++) {
        unsigned char c = (unsigned char)src[i];
        if (isalpha(c)) dst[j++] = (char)toupper(c);
        else if (isspace(c) && j > 0 && dst[j - 1] != ' ') dst[j++] = ' ';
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
    if (td.nombre_limpio[0] == '\0') strcpy(td.nombre_limpio, "ADA WYNN");

    td.dia_raw = d > 0 ? d : 1;
    td.mes_raw = m > 0 ? m : 1;
    td.ano_raw = y > 0 ? y : 1940;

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
    if (n_letters == 0) { letters[0] = 'A'; end_word[0] = 1; n_letters = 1; }

    for (int i = 0; i < 9; i++) {
        int idx = i % n_letters;
        char ch = letters[idx];
        int raw = (ch - 'A') + 1;
        td.lineas[i].ch = ch;
        td.lineas[i].raw = raw;
        td.lineas[i].red = reduce_to_single(raw);
        td.lineas[i].mark_x = end_word[idx];
    }

    td.sq_juv = make_num(td.lineas[0].raw + td.lineas[1].raw + td.lineas[2].raw + td.mes_n.raw, 1);
    td.sq_fue = make_num(td.lineas[3].raw + td.lineas[4].raw + td.lineas[5].raw + td.dia_n.raw, 1);
    td.sq_sab = make_num(td.lineas[6].raw + td.lineas[7].raw + td.lineas[8].raw + td.ano_n.raw, 1);

    for (int i = 0; i < 9; i++) {
        int e1 = EDAD_INI[i], e2 = EDAD_FIN[i], sq_idx = i / 3;
        NumTri sq = (sq_idx == 0) ? td.sq_juv : (sq_idx == 1 ? td.sq_fue : td.sq_sab);
        NumTri side = (sq_idx == 0) ? td.mes_n : (sq_idx == 1 ? td.dia_n : td.ano_n);
        NumTri trio[3] = { sq, side, td.leccion };
        for (int k = 0; k < 3; k++) {
            char ex[24];
            fmt_exp(trio[k], ex, sizeof(ex));
            int a = e1 + trio[k].red, b = e2 - trio[k].red;
            td.mayor[td.n_mayor].edad = a; td.mayor[td.n_mayor].ano = td.ano_raw + a;
            strcpy(td.mayor[td.n_mayor++].exp, ex);
            td.mayor[td.n_mayor].edad = b; td.mayor[td.n_mayor].ano = td.ano_raw + b;
            strcpy(td.mayor[td.n_mayor++].exp, ex);
        }
        LetraLinea l = td.lineas[i];
        int a = e1 + l.red, b = e2 - l.red;
        int e_low = a <= b ? a : b, e_high = a <= b ? b : a;
        td.menor[td.n_menor].edad = e_low; td.menor[td.n_menor].ano = td.ano_raw + e_low;
        fmt_exp(make_num(l.raw + sq.raw, 1), td.menor[td.n_menor++].exp, 24);
        td.menor[td.n_menor].edad = e_high; td.menor[td.n_menor].ano = td.ano_raw + e_high;
        fmt_exp(make_num(l.raw + side.raw, 1), td.menor[td.n_menor++].exp, 24);
    }

    qsort(td.mayor, td.n_mayor, sizeof(ExpRow), cmp_exp_row);
    qsort(td.menor, td.n_menor, sizeof(ExpRow), cmp_exp_row);
}

static void draw_text_c(HDC hdc, int x, int y, const char *txt, int size, int bold, COLORREF col) {
    HFONT f = CreateFontA(size, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL,
                          FALSE, FALSE, FALSE, ANSI_CHARSET,
                          OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                          CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial");
    HFONT old = (HFONT)SelectObject(hdc, f);
    SetTextColor(hdc, col);
    SetBkMode(hdc, TRANSPARENT);
    SIZE sz;
    GetTextExtentPoint32A(hdc, txt, (int)strlen(txt), &sz);
    TextOutA(hdc, x - sz.cx / 2, y - sz.cy / 2, txt, (int)strlen(txt));
    SelectObject(hdc, old);
    DeleteObject(f);
}

static void draw_cell_gdi(HDC hdc, int x, int y, int w, int h, COLORREF bg,
                          const char *txt, int fsize, int bold, int pen_w) {
    HBRUSH br = CreateSolidBrush(bg);
    HPEN pen = CreatePen(PS_SOLID, pen_w, RGB(0, 0, 0));
    HBRUSH oldBr = (HBRUSH)SelectObject(hdc, br);
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    Rectangle(hdc, x, y, x + w, y + h);
    SelectObject(hdc, oldBr);
    SelectObject(hdc, oldPen);
    DeleteObject(br);
    DeleteObject(pen);
    if (txt && txt[0]) {
        draw_text_c(hdc, x + w / 2, y + h / 2, txt, fsize, bold, RGB(0, 0, 0));
    }
}

static void paint_scene(HDC hdc, int ox, int oy) {
    draw_text_c(hdc, ox + 380, oy + 26, "EL TRIANGULO DIVINO", 22, 1, RGB(0, 0, 0));

    int Ax = ox + 230, Ay = oy + 285;
    int Dx = ox + 230, Dy = oy + 435;
    int Gx = ox + 430, Gy = oy + 435;
    int Bx = Ax - 150, By = Ay;
    int Cx = Dx - 150, Cy = Dy;
    int Ex = Dx, Ey = Dy + 200;
    int Fx = Gx, Fy = Gy + 200;
    int Ix = Ax + 150, Iy = Ay - 200;
    int Hx = Gx + 150, Hy = Gy - 200;

    HPEN pen = CreatePen(PS_SOLID, 2, RGB(26, 26, 26));
    HPEN oldPen = (HPEN)SelectObject(hdc, pen);
    POINT juv[4] = {{Ax,Ay},{Bx,By},{Cx,Cy},{Dx,Dy}};
    POINT fue[4] = {{Dx,Dy},{Ex,Ey},{Fx,Fy},{Gx,Gy}};
    POINT sab[4] = {{Gx,Gy},{Hx,Hy},{Ix,Iy},{Ax,Ay}};
    Polygon(hdc, juv, 4);
    Polygon(hdc, fue, 4);
    Polygon(hdc, sab, 4);
    SelectObject(hdc, oldPen);
    DeleteObject(pen);

    draw_text_c(hdc, Ax - 10, Ay - 12, "A", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Bx - 14, By - 10, "B", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Cx - 14, Cy + 12, "C", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Dx - 14, Dy + 14, "D", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Ex - 12, Ey + 14, "E", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Fx + 12, Fy + 14, "F", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Gx + 14, Gy + 12, "G", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Hx + 16, Hy,      "H", 16, 1, RGB(0,0,0));
    draw_text_c(hdc, Ix + 4,  Iy - 14, "I", 16, 1, RGB(0,0,0));

    COLORREF cGray = RGB(90, 90, 90);
    draw_text_c(hdc, Ax - 14, Ay + 14, "0",  12, 0, cGray);
    draw_text_c(hdc, Bx + 14, By + 14, "9",  12, 0, cGray);
    draw_text_c(hdc, Cx + 16, Cy - 14, "18", 12, 0, cGray);
    draw_text_c(hdc, Dx + 16, Dy + 16, "27", 12, 0, cGray);
    draw_text_c(hdc, Ex + 16, Ey - 14, "36", 12, 0, cGray);
    draw_text_c(hdc, Fx - 16, Fy - 14, "45", 12, 0, cGray);
    draw_text_c(hdc, Gx - 10, Gy - 18, "54", 12, 0, cGray);
    draw_text_c(hdc, Hx - 20, Hy + 2,  "63", 12, 0, cGray);
    draw_text_c(hdc, Ix - 4,  Iy + 20, "72", 12, 0, cGray);
    draw_text_c(hdc, Ax + 22, Ay - 2,  "81", 12, 0, cGray);

    char b[48];
    fmt_letra(td.lineas[0], b, sizeof(b)); draw_text_c(hdc, (Ax+Bx)/2, Ay - 16, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[1], b, sizeof(b)); draw_text_c(hdc, Bx - 28, (By+Cy)/2, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[2], b, sizeof(b)); draw_text_c(hdc, (Cx+Dx)/2, Cy + 18, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[3], b, sizeof(b)); draw_text_c(hdc, Dx - 34, (Dy+Ey)/2, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[4], b, sizeof(b)); draw_text_c(hdc, (Ex+Fx)/2, Ey + 18, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[5], b, sizeof(b)); draw_text_c(hdc, Gx + 34, (Gy+Fy)/2, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[6], b, sizeof(b)); draw_text_c(hdc, (Gx+Hx)/2 + 24, (Gy+Hy)/2 + 12, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[7], b, sizeof(b)); draw_text_c(hdc, (Hx+Ix)/2 + 20, (Hy+Iy)/2 - 14, b, 14, 1, RGB(0,0,0));
    fmt_letra(td.lineas[8], b, sizeof(b)); draw_text_c(hdc, (Ix+Ax)/2 - 24, (Iy+Ay)/2 - 14, b, 14, 1, RGB(0,0,0));

    int vx[9] = {Bx, Cx, Dx, Ex, Fx, Gx, Hx, Ix, Ax};
    int vy[9] = {By, Cy, Dy, Ey, Fy, Gy, Hy, Iy, Ay};
    for (int i = 0; i < 9; i++) {
        if (td.lineas[i].mark_x) draw_text_c(hdc, vx[i], vy[i], "X", 18, 1, RGB(210, 20, 20));
    }

    fmt_num(td.mes_n, b, sizeof(b)); draw_text_c(hdc, Ax - 22, (Ay+Dy)/2, b, 13, 1, RGB(0,0,0));
    fmt_num(td.dia_n, b, sizeof(b)); draw_text_c(hdc, (Dx+Gx)/2, Dy - 14, b, 13, 1, RGB(0,0,0));
    char b_ano[64];
    fmt_num(td.ano_n, b, sizeof(b));
    snprintf(b_ano, sizeof(b_ano), "%d=%s", td.ano_raw, b);
    draw_text_c(hdc, (Ax+Gx)/2 + 14, (Ay+Gy)/2 - 14, b_ano, 13, 1, RGB(0,0,0));

    fmt_num(td.sq_juv, b, sizeof(b)); draw_text_c(hdc, (Ax+Cx)/2, (Ay+Cy)/2, b, 22, 1, RGB(0,0,0));
    draw_text_c(hdc, (Ax+Cx)/2, (Ay+Cy)/2 + 22, "Juventud", 12, 0, RGB(0,0,0));

    fmt_num(td.sq_fue, b, sizeof(b)); draw_text_c(hdc, (Dx+Fx)/2, (Dy+Fy)/2, b, 22, 1, RGB(0,0,0));
    draw_text_c(hdc, (Dx+Fx)/2, (Dy+Fy)/2 + 22, "Fuerza", 12, 0, RGB(0,0,0));

    fmt_num(td.sq_sab, b, sizeof(b)); draw_text_c(hdc, (Ax+Hx)/2, (Ay+Hy)/2, b, 22, 1, RGB(0,0,0));
    draw_text_c(hdc, (Ax+Hx)/2, (Ay+Hy)/2 + 22, "Sabiduria", 12, 0, RGB(0,0,0));

    fmt_num(td.leccion, b, sizeof(b)); draw_text_c(hdc, Ax + 66, Dy - 46, b, 20, 1, RGB(0,0,0));

    int tx = ox + 20, ty = oy + TABLE_Y, tw = 720, half = 360, cw = 120;
    draw_cell_gdi(hdc, tx,        ty, half, H_TOP, RGB(255,255,255), "Proceso Mayor", 21, 1, 2);
    draw_cell_gdi(hdc, tx + half, ty, half, H_TOP, RGB(255,255,255), "Proceso Menor", 21, 1, 2);

    int sy = ty + H_TOP;
    COLORREF cOrg = RGB(255, 143, 0);
    draw_cell_gdi(hdc, tx,          sy, cw, H_SUB, cOrg, "Edad",        14, 1, 1);
    draw_cell_gdi(hdc, tx + cw,     sy, cw, H_SUB, cOrg, "Ano",         14, 1, 1);
    draw_cell_gdi(hdc, tx + 2 * cw, sy, cw, H_SUB, cOrg, "Experiencia", 14, 1, 1);
    draw_cell_gdi(hdc, tx + half,          sy, cw, H_SUB, cOrg, "Edad",        14, 1, 1);
    draw_cell_gdi(hdc, tx + half + cw,     sy, cw, H_SUB, cOrg, "Ano",         14, 1, 1);
    draw_cell_gdi(hdc, tx + half + 2 * cw, sy, cw, H_SUB, cOrg, "Experiencia", 14, 1, 1);

    int max_rows = td.n_mayor > td.n_menor ? td.n_mayor : td.n_menor;
    int ry = sy + H_SUB;
    COLORREF cGrn = RGB(214, 255, 214);
    COLORREF cYel = RGB(255, 219, 31);
    COLORREF cLil = RGB(204, 158, 255);

    for (int i = 0; i < max_rows; i++) {
        char be[16], ba[16];
        if (i < td.n_mayor) {
            snprintf(be, sizeof(be), "%d", td.mayor[i].edad);
            snprintf(ba, sizeof(ba), "%d", td.mayor[i].ano);
            draw_cell_gdi(hdc, tx,          ry, cw, H_ROW, cGrn, be,               13, 1, 1);
            draw_cell_gdi(hdc, tx + cw,     ry, cw, H_ROW, cYel, ba,               13, 1, 1);
            draw_cell_gdi(hdc, tx + 2 * cw, ry, cw, H_ROW, cLil, td.mayor[i].exp,  13, 1, 1);
        } else {
            draw_cell_gdi(hdc, tx,          ry, cw, H_ROW, RGB(255,255,255), "", 12, 0, 1);
            draw_cell_gdi(hdc, tx + cw,     ry, cw, H_ROW, RGB(255,255,255), "", 12, 0, 1);
            draw_cell_gdi(hdc, tx + 2 * cw, ry, cw, H_ROW, RGB(255,255,255), "", 12, 0, 1);
        }
        if (i < td.n_menor) {
            snprintf(be, sizeof(be), "%d", td.menor[i].edad);
            snprintf(ba, sizeof(ba), "%d", td.menor[i].ano);
            draw_cell_gdi(hdc, tx + half,          ry, cw, H_ROW, cGrn, be,              13, 1, 1);
            draw_cell_gdi(hdc, tx + half + cw,     ry, cw, H_ROW, cYel, ba,              13, 1, 1);
            draw_cell_gdi(hdc, tx + half + 2 * cw, ry, cw, H_ROW, cLil, td.menor[i].exp, 13, 1, 1);
        } else {
            draw_cell_gdi(hdc, tx + half,          ry, cw, H_ROW, RGB(255,255,255), "", 12, 0, 1);
            draw_cell_gdi(hdc, tx + half + cw,     ry, cw, H_ROW, RGB(255,255,255), "", 12, 0, 1);
            draw_cell_gdi(hdc, tx + half + 2 * cw, ry, cw, H_ROW, RGB(255,255,255), "", 12, 0, 1);
        }
        ry += H_ROW;
    }
}

static void guardar_png(HWND hwnd) {
    WCHAR path[MAX_PATH] = L"triangulo_divino.png";
    OPENFILENAMEW ofn = {0};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"Imagen PNG (*.png)\0*.png\0Todos los archivos (*.*)\0*.*\0";
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"png";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;

    if (!GetSaveFileNameW(&ofn)) return;

    int w = BASE_W;
    int h = get_content_h();
    HDC hdcScreen = GetDC(hwnd);
    HDC hdcMem = CreateCompatibleDC(hdcScreen);
    HBITMAP hbm = CreateCompatibleBitmap(hdcScreen, w, h);
    HBITMAP oldBm = (HBITMAP)SelectObject(hdcMem, hbm);

    RECT full = { 0, 0, w, h };
    FillRect(hdcMem, &full, (HBRUSH)GetStockObject(WHITE_BRUSH));
    paint_scene(hdcMem, 0, 0);
    SelectObject(hdcMem, oldBm);

    ULONG_PTR gdiToken = 0;
    Gdiplus::GdiplusStartupInput gdiInput;
    if (Gdiplus::GdiplusStartup(&gdiToken, &gdiInput, NULL) == Gdiplus::Ok) {
        Gdiplus::Bitmap *bmp = Gdiplus::Bitmap::FromHBITMAP(hbm, NULL);
        CLSID clsidPng;
        if (bmp && bmp->GetLastStatus() == Gdiplus::Ok &&
            get_encoder_clsid(L"image/png", &clsidPng) >= 0 &&
            bmp->Save(path, &clsidPng, NULL) == Gdiplus::Ok) {
            MessageBoxW(hwnd, L"PNG guardado correctamente.", L"Triangl3", MB_ICONINFORMATION);
        } else {
            MessageBoxW(hwnd, L"No se pudo exportar el PNG.", L"Triangl3", MB_ICONERROR);
        }
        delete bmp;
        Gdiplus::GdiplusShutdown(gdiToken);
    }

    DeleteObject(hbm);
    DeleteDC(hdcMem);
    ReleaseDC(hwnd, hdcScreen);
}

static void update_scrollbar(HWND hwnd) {
    RECT rc;
    GetClientRect(hwnd, &rc);
    int page = rc.bottom - rc.top;
    int total = get_content_h();
    if (g_scroll_y > total - page) g_scroll_y = total - page;
    if (g_scroll_y < 0) g_scroll_y = 0;

    SCROLLINFO si = { sizeof(si), SIF_RANGE | SIF_PAGE | SIF_POS, 0, total, (UINT)page, g_scroll_y, 0 };
    SetScrollInfo(hwnd, SB_VERT, &si, TRUE);
}

static LRESULT CALLBACK CanvasProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_SIZE:
            update_scrollbar(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        case WM_VSCROLL: {
            SCROLLINFO si = { sizeof(si), SIF_ALL };
            GetScrollInfo(hwnd, SB_VERT, &si);
            int y = si.nPos;
            switch (LOWORD(wParam)) {
                case SB_LINEUP: y -= 30; break;
                case SB_LINEDOWN: y += 30; break;
                case SB_PAGEUP: y -= (int)si.nPage; break;
                case SB_PAGEDOWN: y += (int)si.nPage; break;
                case SB_THUMBTRACK: y = si.nTrackPos; break;
            }
            g_scroll_y = y;
            update_scrollbar(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        case WM_MOUSEWHEEL: {
            int delta = GET_WHEEL_DELTA_WPARAM(wParam);
            g_scroll_y -= (delta / WHEEL_DELTA) * 60;
            update_scrollbar(hwnd);
            InvalidateRect(hwnd, NULL, TRUE);
            return 0;
        }
        case WM_PAINT: {
            PAINTSTRUCT ps;
            HDC hdc = BeginPaint(hwnd, &ps);
            RECT rc;
            GetClientRect(hwnd, &rc);
            FillRect(hdc, &rc, (HBRUSH)GetStockObject(WHITE_BRUSH));
            int ox = (rc.right > BASE_W) ? (rc.right - BASE_W) / 2 : 0;
            paint_scene(hdc, ox, -g_scroll_y);
            EndPaint(hwnd, &ps);
            return 0;
        }
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

static void recalcular(void) {
    char nom[256], sd[16], sm[16], sy[16];
    GetWindowTextA(hEditNom, nom, sizeof(nom));
    GetWindowTextA(hEditDia, sd, sizeof(sd));
    GetWindowTextA(hEditMes, sm, sizeof(sm));
    GetWindowTextA(hEditAno, sy, sizeof(sy));
    calcular_triangulo(nom, atoi(sd), atoi(sm), atoi(sy));
    g_scroll_y = 0;
    update_scrollbar(hCanvas);
    InvalidateRect(hCanvas, NULL, TRUE);
}

static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
        case WM_CREATE: {
            HICON hIcon = LoadIcon(GetModuleHandle(NULL), MAKEINTRESOURCE(IDI_ICON1));
            if (hIcon) {
                SendMessage(hwnd, WM_SETICON, ICON_BIG, (LPARAM)hIcon);
                SendMessage(hwnd, WM_SETICON, ICON_SMALL, (LPARAM)hIcon);
            }

            CreateWindowA("STATIC", "Nombres:", WS_CHILD | WS_VISIBLE, 10, 12, 60, 20, hwnd, NULL, NULL, NULL);
            hEditNom = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "Ada Wynn",
                        WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 72, 9, 200, 24, hwnd, (HMENU)101, NULL, NULL);
            CreateWindowA("STATIC", "Dia:", WS_CHILD | WS_VISIBLE, 280, 12, 30, 20, hwnd, NULL, NULL, NULL);
            hEditDia = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "12",
                        WS_CHILD | WS_VISIBLE | ES_NUMBER, 312, 9, 40, 24, hwnd, (HMENU)102, NULL, NULL);
            CreateWindowA("STATIC", "Mes:", WS_CHILD | WS_VISIBLE, 360, 12, 32, 20, hwnd, NULL, NULL, NULL);
            hEditMes = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "11",
                        WS_CHILD | WS_VISIBLE | ES_NUMBER, 394, 9, 40, 24, hwnd, (HMENU)103, NULL, NULL);
            CreateWindowA("STATIC", "Ano:", WS_CHILD | WS_VISIBLE, 442, 12, 32, 20, hwnd, NULL, NULL, NULL);
            hEditAno = CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "1940",
                        WS_CHILD | WS_VISIBLE | ES_NUMBER, 476, 9, 58, 24, hwnd, (HMENU)104, NULL, NULL);
            CreateWindowA("BUTTON", "Calcular", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                        544, 8, 86, 26, hwnd, (HMENU)201, NULL, NULL);
            CreateWindowA("BUTTON", "Guardar PNG", WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                        638, 8, 106, 26, hwnd, (HMENU)202, NULL, NULL);

            WNDCLASS wc = {0};
            wc.lpfnWndProc = CanvasProc;
            wc.hInstance = GetModuleHandle(NULL);
            wc.lpszClassName = L"Triangl3Canvas";
            wc.hbrBackground = (HBRUSH)GetStockObject(WHITE_BRUSH);
            wc.hCursor = LoadCursor(NULL, IDC_ARROW);
            RegisterClass(&wc);

            hCanvas = CreateWindowEx(0, L"Triangl3Canvas", L"",
                        WS_CHILD | WS_VISIBLE | WS_VSCROLL,
                        0, 44, 780, 600, hwnd, NULL, GetModuleHandle(NULL), NULL);
            return 0;
        }
        case WM_SIZE: {
            int w = LOWORD(lParam), h = HIWORD(lParam);
            MoveWindow(hCanvas, 0, 44, w, h - 44, TRUE);
            return 0;
        }
        case WM_COMMAND:
            if (LOWORD(wParam) == 201) recalcular();
            else if (LOWORD(wParam) == 202) guardar_png(hwnd);
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProc(hwnd, msg, wParam, lParam);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow) {
    (void)hPrev; (void)lpCmd; (void)nShow;
    calcular_triangulo("Ada Wynn", 12, 11, 1940);

    WNDCLASS wc = {0};
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.lpszClassName = L"Triangl3MainWin";
    wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
    wc.hIcon = LoadIcon(hInst, MAKEINTRESOURCE(IDI_ICON1));
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    RegisterClass(&wc);

    HWND hwnd = CreateWindowEx(0, L"Triangl3MainWin", L"El Triangulo Divino - Triangl3",
                    WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                    CW_USEDEFAULT, CW_USEDEFAULT, 820, 760,
                    NULL, NULL, hInst, NULL);
    (void)hwnd;

    MSG msg;
    while (GetMessage(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessage(&msg);
    }
    return (int)msg.wParam;
}

