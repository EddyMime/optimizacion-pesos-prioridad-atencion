// =============================================================
// Tablas del artículo (Experimentos 1 y 2)
// Programa: lee las tablas CSV de resultados y calcula los valores
//           que se reportan en el artículo: promedio (desviación
//           estándar) de los pesos de cada algoritmo en las 3 semillas,
//           fallas, comparación contra C.U.R. y prueba de Wilcoxon.
// Realizado por: Edwin Baruch Zamora Carmona
// Instituto de Investigaciones en Inteligencia Artificial,
// Universidad Veracruzana, Xalapa, Veracruz 91097, México.
// 15/12/2026
// Entrada:  Experimento X/resultados/E?_tabla_*.csv
// Salida:   Tablas/tablas_articulo.txt y Tablas/tablas_articulo.tex
// =============================================================

#define _CRT_SECURE_NO_WARNINGS

// Librerias
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAX_ALG 5
#define MAX_COL 40

const char *ALG[MAX_ALG] = { "Hooke-Jeeves", "Nelder-Mead", "Powell + seccion dorada", "Cauchy h=0.25", "Cauchy h=1e-4" };
const char *ALG_TEX[MAX_ALG] = { "Hooke-Jeeves", "Nelder-Mead", "Powell + secci\\'on dorada", "Cauchy, $h=0.25$", "Cauchy, $h=10^{-4}$" };

// Valores de un algoritmo en sus 3 semillas
typedef struct { int n; double w[3][3], fallas[3], rohe_val[3], menos_cur[3], p[3], evals[3]; } Datos;
typedef struct { char nombre[64]; double rohe, fallas; } Regla;

FILE *TXT, *TEX;

// Imprime en pantalla y en el archivo de texto
void salida(const char *t) { printf("%s", t); if (TXT) fputs(t, TXT); }

int campos(char *linea, char **c, int max)
{
    int n = 0; char *p = linea;
    linea[strcspn(linea, "\r\n")] = 0;
    while (n < max) { c[n++] = p; char *coma = strchr(p, ','); if (!coma) break; *coma = 0; p = coma + 1; }
    return n;
}

// Busca una columna por su nombre en el encabezado (o por el inicio de su nombre)
int columna(char **enc, int n, const char *nombre)
{
    for (int i = 0; i < n; i++) if (strncmp(enc[i], nombre, strlen(nombre)) == 0) return i;
    return -1;
}

double media(const double *x, int n) { double s = 0; for (int i = 0; i < n; i++) s += x[i]; return n ? s / n : 0; }
double desv(const double *x, int n)
{
    if (n < 2) return 0;
    double m = media(x, n), s = 0;
    for (int i = 0; i < n; i++) s += (x[i] - m) * (x[i] - m);
    return sqrt(s / (n - 1));
}
double maximo(const double *x, int n) { double m = -1e300; for (int i = 0; i < n; i++) if (x[i] > m) m = x[i]; return m; }

// Lee la tabla de algoritmos de un experimento
int leer_algoritmos(const char *archivo, Datos *D)
{
    char linea[2048], copia[2048], *enc[MAX_COL], *c[MAX_COL];
    FILE *fp = fopen(archivo, "r");
    memset(D, 0, sizeof(Datos) * MAX_ALG);
    if (!fp) { printf("No encontre %s\n", archivo); return 0; }
    if (!fgets(copia, sizeof(copia), fp)) { fclose(fp); return 0; }
    int ne = campos(copia, enc, MAX_COL);
    int cw = columna(enc, ne, "w1_u"), cf = columna(enc, ne, "fallas_val"), cev = columna(enc, ne, "evaluaciones");
    int crv = columna(enc, ne, "rohe_val");
    int cmc = columna(enc, ne, "pct_menos_fallas_vs_C");
    int cp = columna(enc, ne, "p_wilcoxon_vs_CUR");
    while (fgets(linea, sizeof(linea), fp)) {
        int n = campos(linea, c, MAX_COL);
        if (n < ne) continue;
        for (int a = 0; a < MAX_ALG; a++) {
            if (strcmp(c[1], ALG[a]) != 0 || D[a].n >= 3) continue;
            int k = D[a].n++;
            for (int j = 0; j < 3; j++) D[a].w[j][k] = atof(c[cw + j]);
            D[a].fallas[k] = atof(c[cf]);
            D[a].evals[k] = atof(c[cev]);
            D[a].rohe_val[k] = atof(c[crv]);
            D[a].menos_cur[k] = cmc >= 0 ? atof(c[cmc]) : 0;
            D[a].p[k] = cp >= 0 ? atof(c[cp]) : -1;
        }
    }
    fclose(fp);
    return 1;
}

int leer_reglas(const char *archivo, Regla *R)
{
    char linea[512], *c[MAX_COL];
    int n = 0;
    FILE *fp = fopen(archivo, "r");
    if (!fp) { printf("No encontre %s\n", archivo); return 0; }
    if (!fgets(linea, sizeof(linea), fp)) { fclose(fp); return 0; }
    while (fgets(linea, sizeof(linea), fp) && n < 10) {
        if (campos(linea, c, MAX_COL) < 3) continue;
        strcpy(R[n].nombre, c[0]); R[n].rohe = atof(c[1]); R[n].fallas = atof(c[2]); n++;
    }
    fclose(fp);
    return n;
}

// Tabla de un experimento: algoritmos (promedio de las 3 semillas) y reglas fijas
void tabla(int exp, const char *archivo_alg, const char *archivo_reg)
{
    Datos D[MAX_ALG]; Regla R[10]; char t[2048];
    if (!leer_algoritmos(archivo_alg, D)) return;
    int nr = leer_reglas(archivo_reg, R);
    double cur_rohe = nr ? R[0].rohe : 0, cur_fallas = nr ? R[0].fallas : 0;

    sprintf(t, "\n================ EXPERIMENTO %d ================\n", exp); salida(t);
    salida("Algoritmo                 w1 (u)          w2 (r)          w3 (v)          Fallas  -%CUR   ROHE vs CUR  p max (Wilcoxon)  Evals\n");
    fprintf(TEX, "%% ---- Experimento %d: algoritmos (promedio y desviacion estandar de las 3 semillas) ----\n", exp);
    for (int a = 0; a < MAX_ALG; a++) {
        Datos *d = &D[a]; int n = d->n;
        if (n == 0) continue;
        double mc = 100.0 * (cur_fallas - media(d->fallas, n)) / cur_fallas;
        double rc = 100.0 * (media(d->rohe_val, n) / cur_rohe - 1.0);   // ROHE de validación contra C.U.R.
        sprintf(t, "%-25s %.3f (%.3f)   %.3f (%.3f)   %.3f (%.3f)   %6.2f  %5.1f%%  %+7.2f%%    %10.2e      %5.0f\n", ALG[a],
                media(d->w[0], n), desv(d->w[0], n), media(d->w[1], n), desv(d->w[1], n), media(d->w[2], n), desv(d->w[2], n),
                media(d->fallas, n), mc, rc, maximo(d->p, n), media(d->evals, n));
        salida(t);
        if (exp == 1)
            fprintf(TEX, "%s & $%.3f\\,(%.3f)$ & $%.3f\\,(%.3f)$ & $%.3f$ & $%+.1f\\%%$ & $%.2f$ & $%.0f$ \\\\\n", ALG_TEX[a],
                    media(d->w[0], n), desv(d->w[0], n), media(d->w[1], n), desv(d->w[1], n), media(d->w[2], n),
                    rc, media(d->fallas, n), media(d->evals, n));
        else
            fprintf(TEX, "%s & $%.3f\\,(%.3f)$ & $%.3f\\,(%.3f)$ & $%.3f\\,(%.3f)$ & $%.2f$ & $%+.1f\\%%$ & $%.0f$ \\\\\n", ALG_TEX[a],
                    media(d->w[0], n), desv(d->w[0], n), media(d->w[1], n), desv(d->w[1], n), media(d->w[2], n), desv(d->w[2], n),
                    media(d->fallas, n), -mc, media(d->evals, n));
    }
    salida("\nReglas fijas (validacion)          ROHE        ROHE vs CUR   Fallas    Fallas vs CUR\n");
    fprintf(TEX, "%% ---- Experimento %d: reglas fijas ----\n", exp);
    for (int q = 0; q < nr; q++) {
        double dr = 100.0 * (R[q].rohe / cur_rohe - 1.0), df = 100.0 * (R[q].fallas / cur_fallas - 1.0);
        sprintf(t, "%-32s %10.6f   %+8.2f%%   %8.2f   %+8.1f%%\n", R[q].nombre, R[q].rohe, dr, R[q].fallas, df);
        salida(t);
        if (exp == 1) fprintf(TEX, "%s & -- & -- & -- & $%+.1f\\%%$ & $%.2f$ & -- \\\\\n", R[q].nombre, dr, R[q].fallas);
        else fprintf(TEX, "%s & -- & -- & -- & $%.2f$ & %s & -- \\\\\n", R[q].nombre, R[q].fallas,
                     R[q].fallas > 4 * cur_fallas ? "--" : (sprintf(t, "$%+.1f\\%%$", df), t));
    }
    fprintf(TEX, "\n");
}

// =============================================================
// Programa principal
// =============================================================

int main(void)
{
    TXT = fopen("tablas_articulo.txt", "w");
    TEX = fopen("tablas_articulo.tex", "w");
    if (!TEX) { printf("No pude escribir tablas_articulo.tex\n"); return 1; }
    salida("Tablas del articulo (calculadas a partir de los CSV de resultados)\n");

    // Paso 1
    tabla(1, "../Experimento 1/resultados/E1_tabla_resultados.csv", "../Experimento 1/resultados/E1_tabla_reglas.csv");
    // Paso 2
    tabla(2, "../Experimento 2/resultados/E2_tabla_algoritmos.csv", "../Experimento 2/resultados/E2_tabla_reglas.csv");

    salida("\n(-%CUR = porcentaje de fallas menos que C.U.R.; p max = el mayor p de Wilcoxon contra C.U.R. de las 3 semillas)\n");
    salida("Guardadas: Tablas/tablas_articulo.txt y Tablas/tablas_articulo.tex (filas para pegar en las tablas del articulo)\n");
    if (TXT) fclose(TXT);
    fclose(TEX);
    return 0;
}
