// =============================================================
// Gráficas de los Experimentos 1 y 2
// Programa: lee las tablas CSV de resultados y dibuja las gráficas
//           en formato SVG (el .bat las convierte también a PNG)
// Gráficas: (1) dónde encuentra cada algoritmo el óptimo en el símplex
//           (2) convergencia de los 4 algoritmos
//           (3) fallas en validación contra las reglas fijas
// Realizado por: Edwin Baruch Zamora Carmona
// Instituto de Investigaciones en Inteligencia Artificial,
// Universidad Veracruzana, Xalapa, Veracruz 91097, México.
// 14/12/2026
// Entrada:  Experimento X/resultados/*.csv
// Salida:   Experimento X/graficas/*.svg
// =============================================================

#define _CRT_SECURE_NO_WARNINGS

// Librerias
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#include <direct.h>
#define CREAR_CARPETA(c) _mkdir(c)
#else
#include <sys/stat.h>
#define CREAR_CARPETA(c) mkdir(c, 0755)
#endif

#define PI 3.14159265358979323846
#define MAX_FILAS  4000
#define MAX_ALG    5
#define MAX_JUEGOS 3

// Algoritmos (mismo orden y colores en todas las gráficas)
const char *ALG[MAX_ALG] = { "Hooke-Jeeves", "Nelder-Mead", "Powell + seccion dorada", "Cauchy h=0.25", "Cauchy h=1e-4" };
const char *ALG_ETQ[MAX_ALG] = { "Hooke–Jeeves", "Nelder–Mead", "Powell + secc. dorada", "Cauchy, h = 0.25", "Cauchy, h = 10⁻⁴" };
const char *COLOR[MAX_ALG] = { "#0072B2", "#E69F00", "#009E73", "#CC79A7", "#555555" };

// Datos leídos
typedef struct { char sem[20], alg[40]; double w[3], fallas; } Optimo;
typedef struct { char sem[20], alg[40]; int eval; double rohe; } Traza;
typedef struct { char sem[20]; double w1, w2, rohe; } Malla;
typedef struct { char nombre[48]; double rohe, fallas; } Regla;

Optimo OPT[64];  int n_opt;
Traza  TRZ[MAX_FILAS * 2]; int n_trz;
Malla  MAL[MAX_FILAS];  int n_mal;
Regla  REG[10];  int n_reg;
char   JUEGO[MAX_JUEGOS][20]; int n_juegos;

// =============================================================
// Funciones de lectura
// =============================================================

// Divide una línea CSV por comas (sin comillas)
int campos(char *linea, char **c, int max)
{
    int n = 0;
    char *p = linea;
    linea[strcspn(linea, "\r\n")] = 0;
    while (n < max) {
        c[n++] = p;
        char *coma = strchr(p, ',');
        if (!coma) break;
        *coma = 0; p = coma + 1;
    }
    return n;
}

int indice_alg(const char *a)
{
    for (int i = 0; i < MAX_ALG; i++) if (strcmp(a, ALG[i]) == 0) return i;
    return -1;
}

int indice_juego(const char *s)
{
    for (int i = 0; i < n_juegos; i++) if (strcmp(JUEGO[i], s) == 0) return i;
    if (n_juegos < MAX_JUEGOS) { strcpy(JUEGO[n_juegos], s); return n_juegos++; }
    return -1;
}

// Tabla de algoritmos: columnas semillas, algoritmo, w1, w2, w3, ... y la de fallas
int leer_optimos(const char *archivo, int col_fallas)
{
    char linea[1024], *c[40];
    FILE *fp = fopen(archivo, "r");
    n_opt = 0; n_juegos = 0;
    if (!fp) { printf("  No encontre %s\n", archivo); return 0; }
    if (!fgets(linea, sizeof(linea), fp)) { fclose(fp); return 0; }
    while (fgets(linea, sizeof(linea), fp) && n_opt < 64) {
        int n = campos(linea, c, 40);
        if (n <= col_fallas) continue;
        Optimo *o = &OPT[n_opt++];
        strcpy(o->sem, c[0]); strcpy(o->alg, c[1]);
        for (int j = 0; j < 3; j++) o->w[j] = atof(c[2 + j]);
        o->fallas = atof(c[col_fallas]);
        indice_juego(o->sem);
    }
    fclose(fp);
    return n_opt;
}

int leer_traza(const char *archivo)
{
    char linea[256], *c[8];
    FILE *fp = fopen(archivo, "r");
    n_trz = 0;
    if (!fp) { printf("  No encontre %s (vuelve a correr el experimento para generarlo)\n", archivo); return 0; }
    if (!fgets(linea, sizeof(linea), fp)) { fclose(fp); return 0; }
    while (fgets(linea, sizeof(linea), fp) && n_trz < MAX_FILAS * 2) {
        if (campos(linea, c, 8) < 4) continue;
        Traza *t = &TRZ[n_trz++];
        strcpy(t->sem, c[0]); strcpy(t->alg, c[1]); t->eval = atoi(c[2]); t->rohe = atof(c[3]);
    }
    fclose(fp);
    return n_trz;
}

int leer_malla(const char *archivo)
{
    char linea[256], *c[8];
    FILE *fp = fopen(archivo, "r");
    n_mal = 0;
    if (!fp) { printf("  No encontre %s (vuelve a correr el experimento para generarlo)\n", archivo); return 0; }
    if (!fgets(linea, sizeof(linea), fp)) { fclose(fp); return 0; }
    while (fgets(linea, sizeof(linea), fp) && n_mal < MAX_FILAS) {
        if (campos(linea, c, 8) < 5) continue;
        Malla *m = &MAL[n_mal++];
        strcpy(m->sem, c[0]); m->w1 = atof(c[1]); m->w2 = atof(c[2]); m->rohe = atof(c[4]);
    }
    fclose(fp);
    return n_mal;
}

int leer_reglas(const char *archivo)
{
    char linea[256], *c[8];
    FILE *fp = fopen(archivo, "r");
    n_reg = 0;
    if (!fp) { printf("  No encontre %s\n", archivo); return 0; }
    if (!fgets(linea, sizeof(linea), fp)) { fclose(fp); return 0; }
    while (fgets(linea, sizeof(linea), fp) && n_reg < 10) {
        if (campos(linea, c, 8) < 3) continue;
        Regla *r = &REG[n_reg++];
        strcpy(r->nombre, c[0]); r->rohe = atof(c[1]); r->fallas = atof(c[2]);
    }
    fclose(fp);
    return n_reg;
}

// =============================================================
// Funciones de dibujo (SVG)
// =============================================================

// Mapa de color viridis (interpolación lineal entre 9 colores)
void viridis(double t, char *hex)
{
    static const int c[9][3] = { {68,1,84}, {71,44,122}, {59,81,139}, {44,113,142}, {33,144,141},
                                 {39,173,129}, {92,200,99}, {170,220,50}, {253,231,37} };
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    double x = t * 8; int i = (int)x; if (i > 7) i = 7;
    double f = x - i;
    sprintf(hex, "#%02X%02X%02X", (int)(c[i][0] + f * (c[i + 1][0] - c[i][0])),
            (int)(c[i][1] + f * (c[i + 1][1] - c[i][1])), (int)(c[i][2] + f * (c[i + 1][2] - c[i][2])));
}

void svg_inicio(FILE *s, int ancho, int alto)
{
    fprintf(s, "<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"%d\" height=\"%d\" viewBox=\"0 0 %d %d\" "
               "font-family=\"Arial, Helvetica, sans-serif\">\n", ancho, alto, ancho, alto);
    fprintf(s, "<rect width=\"100%%\" height=\"100%%\" fill=\"white\"/>\n");
}

void texto(FILE *s, double x, double y, const char *t, int tam, const char *ancla, const char *extra)
{
    int con_color = extra && strstr(extra, "fill=") != NULL;
    fprintf(s, "<text x=\"%.1f\" y=\"%.1f\" font-size=\"%d\" text-anchor=\"%s\" %s %s>%s</text>\n",
            x, y, tam, ancla, con_color ? "" : "fill=\"#222\"", extra ? extra : "", t);
}

// Marcador de cada algoritmo: círculo, cuadrado, diamante, triángulo, equis
void marcador(FILE *s, int a, double x, double y, double r)
{
    const char *c = COLOR[a];
    switch (a) {
    case 0: fprintf(s, "<circle cx=\"%.1f\" cy=\"%.1f\" r=\"%.1f\" fill=\"%s\" stroke=\"white\" stroke-width=\"1\"/>\n", x, y, r, c); break;
    case 1: fprintf(s, "<rect x=\"%.1f\" y=\"%.1f\" width=\"%.1f\" height=\"%.1f\" fill=\"%s\" stroke=\"white\" stroke-width=\"1\"/>\n", x - r, y - r, 2 * r, 2 * r, c); break;
    case 2: fprintf(s, "<polygon points=\"%.1f,%.1f %.1f,%.1f %.1f,%.1f %.1f,%.1f\" fill=\"%s\" stroke=\"white\" stroke-width=\"1\"/>\n",
                    x, y - 1.3 * r, x + 1.3 * r, y, x, y + 1.3 * r, x - 1.3 * r, y, c); break;
    case 3: fprintf(s, "<polygon points=\"%.1f,%.1f %.1f,%.1f %.1f,%.1f\" fill=\"%s\" stroke=\"white\" stroke-width=\"1\"/>\n",
                    x, y - 1.3 * r, x + 1.2 * r, y + 0.9 * r, x - 1.2 * r, y + 0.9 * r, c); break;
    default: fprintf(s, "<path d=\"M%.1f %.1fL%.1f %.1fM%.1f %.1fL%.1f %.1f\" stroke=\"%s\" stroke-width=\"3\"/>\n",
                     x - r, y - r, x + r, y + r, x - r, y + r, x + r, y - r, c);
    }
}

void estrella(FILE *s, double x, double y, double r)
{
    fprintf(s, "<polygon points=\"");
    for (int k = 0; k < 10; k++) {
        double ang = -PI / 2 + k * PI / 5, rr = (k % 2) ? r * 0.45 : r;
        fprintf(s, "%.1f,%.1f ", x + rr * cos(ang), y + rr * sin(ang));
    }
    fprintf(s, "\" fill=\"white\" stroke=\"black\" stroke-width=\"1.3\"/>\n");
}

void leyenda(FILE *s, double x, double y, int con_inicio, int con_malla)
{
    double paso = 190;
    for (int a = 0; a < MAX_ALG; a++) {
        double xx = x + (a % 4) * paso, yy = y + (a / 4) * 22;
        marcador(s, a, xx, yy - 4, 5);
        texto(s, xx + 12, yy, ALG_ETQ[a], 13, "start", NULL);
    }
    double xx = x + 1 * paso, yy = y + 22;
    if (con_inicio) { estrella(s, xx, yy - 4, 8); texto(s, xx + 12, yy, "inicio (1,1,1) → (⅓, ⅓, ⅓)", 13, "start", NULL); }
    if (con_malla) {
        xx = x + 2.5 * paso;
        fprintf(s, "<path d=\"M%.1f %.1fh12M%.1f %.1fv12\" stroke=\"#D55E00\" stroke-width=\"2.5\"/>\n", xx - 6, yy - 4, xx, yy - 10);
        texto(s, xx + 12, yy, "mejor punto de la malla", 13, "start", NULL);
    }
}

// =============================================================
// Gráfica 1: óptimos en el símplex de pesos
// =============================================================

void grafica_simplex(const char *archivo, const char *titulo, int relativo)
{
    FILE *s = fopen(archivo, "w");
    if (!s) { printf("  No pude escribir %s\n", archivo); return; }
    int W = 1200, H = 520, S = 300;
    svg_inicio(s, W, H);
    texto(s, 40, 30, titulo, 17, "start", NULL);

    // valores de la malla (relativos al promedio de cada juego si relativo = 1)
    double vmin = 1e300, vmax = -1e300, media[MAX_JUEGOS] = { 0 };
    int cuenta[MAX_JUEGOS] = { 0 };
    for (int i = 0; i < n_mal; i++) { int g = indice_juego(MAL[i].sem); if (g >= 0) { media[g] += MAL[i].rohe; cuenta[g]++; } }
    for (int g = 0; g < n_juegos; g++) if (cuenta[g]) media[g] /= cuenta[g];
    for (int i = 0; i < n_mal; i++) {
        int g = indice_juego(MAL[i].sem); if (g < 0) continue;
        double v = relativo ? 100.0 * (MAL[i].rohe / media[g] - 1.0) : MAL[i].rohe;
        if (v < vmin) vmin = v;
        if (v > vmax) vmax = v;
    }

    for (int g = 0; g < n_juegos; g++) {
        double x0 = 90 + g * 340, y0 = 70;
        char t[80];
        sprintf(t, "%c   semillas %s", 'a' + g, JUEGO[g]);
        texto(s, x0 - 10, y0 - 12, t, 15, "start", "font-weight=\"bold\"");

        // superficie: triángulos de la malla coloreados por el ROHE
        double val[21][21]; int hay[21][21];
        memset(hay, 0, sizeof(hay));
        for (int i = 0; i < n_mal; i++) {
            if (strcmp(MAL[i].sem, JUEGO[g]) != 0) continue;
            int a = (int)floor(MAL[i].w1 * 20 + 0.5), b = (int)floor(MAL[i].w2 * 20 + 0.5);
            if (a < 0 || b < 0 || a > 20 || b > 20) continue;
            val[a][b] = relativo ? 100.0 * (MAL[i].rohe / media[g] - 1.0) : MAL[i].rohe; hay[a][b] = 1;
        }
        int mi = -1, mj = -1; double mv = -1e300;
        for (int a = 0; a <= 20; a++) for (int b = 0; a + b <= 20; b++) if (hay[a][b] && val[a][b] > mv) { mv = val[a][b]; mi = a; mj = b; }
        for (int a = 0; a < 20; a++) for (int b = 0; a + b < 20; b++) {
            for (int tri = 0; tri < 2; tri++) {
                int p[3][2];
                if (tri == 0) { p[0][0] = a; p[0][1] = b; p[1][0] = a + 1; p[1][1] = b; p[2][0] = a; p[2][1] = b + 1; }
                else { if (a + b + 2 > 20) continue; p[0][0] = a + 1; p[0][1] = b; p[1][0] = a + 1; p[1][1] = b + 1; p[2][0] = a; p[2][1] = b + 1; }
                double v = 0; int ok = 1;
                for (int q = 0; q < 3; q++) { if (!hay[p[q][0]][p[q][1]]) ok = 0; else v += val[p[q][0]][p[q][1]] / 3.0; }
                if (!ok) continue;
                char col[8]; viridis((v - vmin) / (vmax - vmin + 1e-300), col);
                fprintf(s, "<polygon points=\"");
                for (int q = 0; q < 3; q++) fprintf(s, "%.1f,%.1f ", x0 + p[q][0] * 0.05 * S, y0 + (1 - p[q][1] * 0.05) * S);
                fprintf(s, "\" fill=\"%s\" stroke=\"%s\" stroke-width=\"0.6\"/>\n", col, col);
            }
        }
        // borde del triángulo y ejes
        fprintf(s, "<path d=\"M%.1f %.1fL%.1f %.1fL%.1f %.1fZ\" fill=\"none\" stroke=\"black\" stroke-width=\"1.2\"/>\n",
                x0, y0 + S, x0 + S, y0 + S, x0, y0);
        for (int k = 0; k <= 2; k++) {
            char e[8]; sprintf(e, "%.1f", k * 0.5);
            fprintf(s, "<path d=\"M%.1f %.1fv5M%.1f %.1fh-5\" stroke=\"black\"/>\n", x0 + k * 0.5 * S, y0 + S, x0, y0 + (1 - k * 0.5) * S);
            texto(s, x0 + k * 0.5 * S, y0 + S + 20, e, 12, "middle", NULL);
            if (g == 0) texto(s, x0 - 9, y0 + (1 - k * 0.5) * S + 4, e, 12, "end", NULL);
        }
        texto(s, x0 + S / 2, y0 + S + 42, "w̃₁ (incertidumbre)", 14, "middle", NULL);
        if (g == 0) {
            char rot[80]; sprintf(rot, "transform=\"rotate(-90 %.1f %.1f)\"", x0 - 45, y0 + S / 2);
            texto(s, x0 - 45, y0 + S / 2, "w̃₂ (riesgo)", 14, "middle", rot);
        }
        {
            char rot[96]; double tx = x0 + 0.5 * S + 12, ty = y0 + 0.5 * S - 12;
            sprintf(rot, "transform=\"rotate(45 %.1f %.1f)\"", tx, ty);
            texto(s, tx, ty, "w̃₃ = 0", 12, "middle", rot);
        }

        // inicio, mejor de la malla y óptimos de los algoritmos
        estrella(s, x0 + S / 3.0, y0 + (1 - 1 / 3.0) * S, 9);
        if (mi >= 0) fprintf(s, "<path d=\"M%.1f %.1fh14M%.1f %.1fv14\" stroke=\"#D55E00\" stroke-width=\"2.5\"/>\n",
                             x0 + mi * 0.05 * S - 7, y0 + (1 - mj * 0.05) * S, x0 + mi * 0.05 * S, y0 + (1 - mj * 0.05) * S - 7);
        for (int a = MAX_ALG - 1; a >= 0; a--)
            for (int i = 0; i < n_opt; i++)
                if (strcmp(OPT[i].sem, JUEGO[g]) == 0 && indice_alg(OPT[i].alg) == a)
                    marcador(s, a, x0 + OPT[i].w[0] * S, y0 + (1 - OPT[i].w[1]) * S, 6);
    }

    // barra de color (solo si hay malla)
    if (n_mal > 0) {
    double bx = 1085, by = 80, bh = 280;
    for (int k = 0; k < 100; k++) {
        char col[8]; viridis(1.0 - k / 99.0, col);
        fprintf(s, "<rect x=\"%.1f\" y=\"%.1f\" width=\"18\" height=\"%.2f\" fill=\"%s\"/>\n", bx, by + k * bh / 100, bh / 100 + 0.5, col);
    }
    fprintf(s, "<rect x=\"%.1f\" y=\"%.1f\" width=\"18\" height=\"%.1f\" fill=\"none\" stroke=\"black\" stroke-width=\"0.8\"/>\n", bx, by, bh);
    for (int k = 0; k <= 4; k++) {
        double v = vmin + (vmax - vmin) * k / 4.0; char e[24];
        if (relativo) sprintf(e, "%+.3f", v); else sprintf(e, "%.4f", v);
        texto(s, bx + 24, by + bh - k * bh / 4 + 4, e, 12, "start", NULL);
    }
    char rot[120]; sprintf(rot, "transform=\"rotate(-90 %.1f %.1f)\"", bx + 92.0, by + bh / 2);
    texto(s, bx + 92, by + bh / 2, relativo ? "ROHE, % sobre la media de la malla" : "ROHE promedio", 13, "middle", rot);
    }

    leyenda(s, 60, 470, 1, n_mal > 0);
    if (n_mal == 0) texto(s, 1150, 508, "(sin malla: corre de nuevo el experimento para el fondo de color)", 12, "end", "fill=\"#666\"");
    fprintf(s, "</svg>\n");
    fclose(s);
    printf("  Guardada: %s\n", archivo);
}

// =============================================================
// Gráfica 2: convergencia (mejor ROHE hasta cada evaluación)
// =============================================================

void grafica_convergencia(const char *archivo, const char *titulo, int relativo)
{
    if (n_trz == 0) return;
    FILE *s = fopen(archivo, "w");
    if (!s) return;
    int W = 1200, H = 460;
    double PW = 330, PH = 260;
    svg_inicio(s, W, H);
    texto(s, 40, 30, titulo, 17, "start", NULL);

    // rango del eje y (mejor hasta el momento, relativo al primer valor si relativo = 1)
    double ymin = 1e300, ymax = -1e300; int emax = 1;
    for (int pasada = 0; pasada < 2; pasada++) {
        for (int g = 0; g < n_juegos; g++) {
            double x0 = 110 + g * 370, y0 = 80;
            if (pasada == 1) {
                char t[80]; sprintf(t, "%c   semillas %s", 'a' + g, JUEGO[g]);
                texto(s, x0 - 10, y0 - 10, t, 15, "start", "font-weight=\"bold\"");
                fprintf(s, "<path d=\"M%.1f %.1fV%.1fH%.1f\" fill=\"none\" stroke=\"black\"/>\n", x0, y0, y0 + PH, x0 + PW);
                for (int d = 0; d <= 2; d++) {                     // eje x logarítmico: 1, 10, 100
                    double ex = pow(10, d); if (ex > emax * 1.5) break;
                    double xx = x0 + PW * log10(ex) / log10(emax);
                    char e[8]; sprintf(e, "%d", (int)ex);
                    fprintf(s, "<path d=\"M%.1f %.1fv5\" stroke=\"black\"/>\n", xx, y0 + PH);
                    texto(s, xx, y0 + PH + 19, e, 12, "middle", NULL);
                }
                texto(s, x0 + PW / 2, y0 + PH + 40, "evaluaciones de f (escala log)", 14, "middle", NULL);
                if (g == 0) {
                    for (int k = 0; k <= 4; k++) {
                        double v = ymin + (ymax - ymin) * k / 4.0, yy = y0 + PH - PH * k / 4.0; char e[24];
                        if (relativo) sprintf(e, "%.4f", v); else sprintf(e, "%.4f", v);
                        fprintf(s, "<path d=\"M%.1f %.1fh-5\" stroke=\"black\"/>\n", x0, yy);
                        texto(s, x0 - 8, yy + 4, e, 12, "end", NULL);
                    }
                    char rot[120]; sprintf(rot, "transform=\"rotate(-90 %.1f %.1f)\"", x0 - 75, y0 + PH / 2);
                    texto(s, x0 - 75, y0 + PH / 2, relativo ? "mejora del ROHE sobre el inicio (%)" : "mejor ROHE hasta el momento", 14, "middle", rot);
                } else {
                    for (int k = 0; k <= 4; k++) fprintf(s, "<path d=\"M%.1f %.1fh-5\" stroke=\"black\"/>\n", x0, y0 + PH - PH * k / 4.0);
                }
            }
            for (int a = 0; a < MAX_ALG; a++) {
                double mejor = -1e300, base = 0; int n = 0;
                double px[1000], py[1000];
                for (int i = 0; i < n_trz; i++) {
                    if (strcmp(TRZ[i].sem, JUEGO[g]) != 0 || indice_alg(TRZ[i].alg) != a) continue;
                    if (n == 0) base = TRZ[i].rohe;
                    if (TRZ[i].rohe > mejor) mejor = TRZ[i].rohe;
                    double v = relativo ? 100.0 * (mejor / base - 1.0) : mejor;
                    if (n < 1000) { px[n] = TRZ[i].eval; py[n] = v; n++; }
                    if (pasada == 0) { if (v < ymin) ymin = v; if (v > ymax) ymax = v; if (TRZ[i].eval > emax) emax = TRZ[i].eval; }
                }
                if (pasada == 1 && n > 0) {
                    double m = (ymax - ymin) * 0.05 + 1e-12;
                    fprintf(s, "<polyline fill=\"none\" stroke=\"%s\" stroke-width=\"2\" points=\"", COLOR[a]);
                    for (int k = 0; k < n; k++) {
                        double xx = x0 + PW * log10(px[k]) / log10(emax);
                        double yy = y0 + PH - PH * (py[k] - ymin + m) / (ymax - ymin + 2 * m);
                        fprintf(s, "%.1f,%.1f ", xx, yy);
                    }
                    fprintf(s, "\"/>\n");
                    marcador(s, a, x0 + PW * log10(px[n - 1]) / log10(emax),
                             y0 + PH - PH * (py[n - 1] - ymin + m) / (ymax - ymin + 2 * m), 5);
                }
            }
        }
        if (pasada == 0 && emax < 10) emax = 10;
    }
    leyenda(s, 60, 420, 0, 0);
    fprintf(s, "</svg>\n");
    fclose(s);
    printf("  Guardada: %s\n", archivo);
}

// =============================================================
// Gráfica 3: fallas en validación (reglas fijas contra algoritmos)
// =============================================================

void grafica_fallas(const char *archivo, const char *titulo)
{
    FILE *s = fopen(archivo, "w");
    if (!s) return;
    int W = 1200, filas = n_reg + MAX_ALG;
    double x0 = 270, x1 = 1120, y0 = 70, dy = 30;
    int H = (int)(y0 + filas * dy + 90);
    svg_inicio(s, W, H);
    texto(s, 40, 32, titulo, 17, "start", NULL);

    // rango (las reglas con más de 4 veces las fallas de C.U.R. quedan fuera del eje)
    double cur = REG[0].fallas, fmin = 1e300, fmax = -1e300;
    char fuera[1024] = "";
    for (int q = 0; q < n_reg; q++) {
        if (REG[q].fallas > 4 * cur) { snprintf(fuera + strlen(fuera), sizeof(fuera) - strlen(fuera), "%s: %.0f fallas, fuera del eje", REG[q].nombre, REG[q].fallas); continue; }
        if (REG[q].fallas < fmin) fmin = REG[q].fallas;
        if (REG[q].fallas > fmax) fmax = REG[q].fallas;
    }
    for (int i = 0; i < n_opt; i++) { if (OPT[i].fallas < fmin) fmin = OPT[i].fallas; if (OPT[i].fallas > fmax) fmax = OPT[i].fallas; }
    double m = (fmax - fmin) * 0.06; fmin -= m; fmax += m;
#define XF(v) (x0 + (x1 - x0) * ((v) - fmin) / (fmax - fmin))

    for (int q = 0; q < n_reg; q++) {
        double y = y0 + q * dy;
        texto(s, x0 - 12, y + 4, REG[q].nombre, 13, "end", NULL);
        if (REG[q].fallas <= 4 * cur)
            fprintf(s, "<circle cx=\"%.1f\" cy=\"%.1f\" r=\"5.5\" fill=\"#999\" stroke=\"white\"/>\n", XF(REG[q].fallas), y);
        else {
            char e[80]; sprintf(e, "%.0f fallas por escenario: fuera del eje →", REG[q].fallas);
            texto(s, x0 + 6, y + 4, e, 12, "start", "fill=\"#666\"");
        }
    }
    fprintf(s, "<path d=\"M%.1f %.1fH%.1f\" stroke=\"#ccc\"/>\n", x0, y0 + (n_reg - 0.5) * dy, x1);
    for (int a = 0; a < MAX_ALG; a++) {
        double y = y0 + (n_reg + a) * dy, suma = 0; int n = 0;
        texto(s, x0 - 12, y + 4, ALG_ETQ[a], 13, "end", NULL);
        for (int i = 0; i < n_opt; i++) if (indice_alg(OPT[i].alg) == a) { marcador(s, a, XF(OPT[i].fallas), y, 5.5); suma += OPT[i].fallas; n++; }
        if (n) fprintf(s, "<path d=\"M%.1f %.1fv20\" stroke=\"%s\" stroke-width=\"2.5\"/>\n", XF(suma / n), y - 10, COLOR[a]);
    }
    // eje x y línea de C.U.R.
    double yb = y0 + filas * dy - 10;
    fprintf(s, "<path d=\"M%.1f %.1fH%.1f\" stroke=\"black\"/>\n", x0, yb, x1);
    double paso = pow(10, floor(log10((fmax - fmin) / 5.0)));
    if ((fmax - fmin) / paso > 25) paso *= 5; else if ((fmax - fmin) / paso > 10) paso *= 2;
    for (double v = ceil(fmin / paso) * paso; v <= fmax + 1e-9; v += paso) {
        char e[16]; sprintf(e, paso >= 1 ? "%.0f" : (paso >= 0.1 ? "%.1f" : "%.2f"), v);
        fprintf(s, "<path d=\"M%.1f %.1fv5\" stroke=\"black\"/>\n", XF(v), yb);
        texto(s, XF(v), yb + 20, e, 12, "middle", NULL);
    }
    fprintf(s, "<path d=\"M%.1f %.1fV%.1f\" stroke=\"#444\" stroke-dasharray=\"5,4\"/>\n", XF(cur), y0 - 18, yb);
    texto(s, XF(cur) - 6, y0 - 22, "C.U.R.", 12, "end", NULL);
    texto(s, (x0 + x1) / 2, yb + 44, "fallas por escenario en validación (← menos = mejor; raya = media de las 3 semillas)", 14, "middle", NULL);
#undef XF
    fprintf(s, "</svg>\n");
    fclose(s);
    printf("  Guardada: %s\n", archivo);
}

// =============================================================
// Programa principal
// =============================================================

int main(void)
{
    printf("Graficas de los Experimentos 1 y 2\n\n");
    CREAR_CARPETA("../Experimento 1/graficas");
    CREAR_CARPETA("../Experimento 2/graficas");

    // Paso 1
    // Experimento 1: leer tablas y dibujar.
    printf("Experimento 1:\n");
    if (leer_optimos("../Experimento 1/resultados/E1_tabla_resultados.csv", 9)) {
        leer_malla("../Experimento 1/resultados/E1_malla.csv");
        leer_traza("../Experimento 1/resultados/E1_convergencia.csv");
        leer_reglas("../Experimento 1/resultados/E1_tabla_reglas.csv");
        grafica_simplex("../Experimento 1/graficas/E1_optimos_simplex.svg",
                                   "Experimento 1: dónde encuentra cada algoritmo el óptimo (K = 1000 por juego de semillas)", 0);
        grafica_convergencia("../Experimento 1/graficas/E1_convergencia.svg",
                             "Experimento 1: convergencia de los 4 algoritmos desde (1, 1, 1)", 0);
        if (n_reg) grafica_fallas("../Experimento 1/graficas/E1_fallas.svg",
                                  "Experimento 1: fallas en validación (1000 escenarios, semillas 10001–11000)");
    }

    // Paso 2
    // Experimento 2: leer tablas y dibujar.
    printf("\nExperimento 2:\n");
    if (leer_optimos("../Experimento 2/resultados/E2_tabla_algoritmos.csv", 8)) {
        leer_malla("../Experimento 2/resultados/E2_malla.csv");
        leer_traza("../Experimento 2/resultados/E2_convergencia.csv");
        leer_reglas("../Experimento 2/resultados/E2_tabla_reglas.csv");
        grafica_simplex("../Experimento 2/graficas/E2_optimos_simplex.svg",
                                   "Experimento 2 (parámetros de Fleet-DAgger): dónde encuentra cada algoritmo el óptimo", 1);
        grafica_convergencia("../Experimento 2/graficas/E2_convergencia.svg",
                             "Experimento 2 (parámetros de Fleet-DAgger): convergencia desde (1, 1, 1)", 1);
        if (n_reg) grafica_fallas("../Experimento 2/graficas/E2_fallas.svg",
                                  "Experimento 2 (parámetros de Fleet-DAgger): fallas en validación");
    }
    printf("\nListo.\n");
    return 0;
}
