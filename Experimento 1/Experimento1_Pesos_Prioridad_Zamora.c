// =============================================================
// Experimento 1: Optimización de los pesos de la función de
//                prioridad de atención humana
// Algoritmos: Hooke-Jeeves, Nelder-Mead, Powell + sección dorada
//             y Cauchy (descenso más pronunciado, gradiente numérico)
// Realizado por: Edwin Baruch Zamora Carmona
// Instituto de Investigaciones en Inteligencia Artificial,
// Universidad Veracruzana, Xalapa, Veracruz 91097, México.
// 14/12/2026
// Función evaluada: f(w) = -(1/K) * suma_k ROHE_k(w)
//   Prioridad:  P_i = w1*u_i + w2*r_i + w3*v_i   (pesos normalizados)
//   ROHE_k   =  (M/N) * S_k / (1 + H_k)
// Datos: 3 juegos de 1000 escenarios (semillas 1-1000, 1001-2000,
//        2001-3000) y 1000 de validación (semillas 10001-11000),
//        leídos de los archivos CSV datos/E1_escenarios_semillas_*.csv
// Uso: Experimento1.exe [w1 w2 w3]   (sin argumentos pregunta el punto inicial)
// Salida: resultados/E1_tabla_resultados.csv, E1_tabla_reglas.csv,
//         E1_convergencia.csv (cada evaluación) y E1_malla.csv (para las gráficas)
// =============================================================

#define _CRT_SECURE_NO_WARNINGS

// Librerias
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>

// Parámetros del simulador (Experimento 1)
#define N        10      // robots
#define M        1       // operadores humanos
#define T        1000    // pasos de simulación
#define TAREAS   60      // tareas por robot
#define T_T      10      // tiempo de una ayuda (teleoperación)
#define T_R      20      // tiempo de un reinicio duro (robot en falla)
#define W_MAX    40      // espera máxima antes de seguir solo
#define THETA    0.85    // umbral para pedir ayuda (u >= THETA o r >= THETA)
#define K_MAX    1000    // escenarios por archivo
#define NVAR     3       // número de pesos (w1, w2, w3)

#define IMPRIMIR 1       // 1 = imprime cada iteración, 0 = solo el resumen

// Reglas de prioridad
#define REGLA_PESOS 0
#define REGLA_CUR   1
#define REGLA_UC    2
#define REGLA_FIFO  3
#define REGLA_RANDOM 4
#define REGLA_CONSTRAINT 5

// Evaluaciones
long evaluaciones = 0;

// Registro de convergencia: cada evaluación de f(w) se guarda en un CSV
FILE *TRAZA = NULL;
char TRAZA_ALG[40] = "", TRAZA_SEM[20] = "";

// Base de datos de escenarios
typedef struct {
    int K;                       // número de escenarios leídos
    int semilla_ini;             // primera semilla del archivo
    float *u, *r, *exito;        // [k][robot][tarea]
    short *dur, *falla;
} Escenarios;

Escenarios *ESC_ACTUAL = NULL;   // escenarios con los que se evalúa f(w)

// Resultado de cada algoritmo
typedef struct {
    char nombre[40];
    char semillas[20];
    double w[NVAR];
    double rohe_ent, mejora_iguales;
    double rohe_val, mejora_cur, fallas_val, menos_fallas_cur, p_wilcoxon_cur;
    long evals;
    double segundos;
} Resultado;

// =============================================================
// Funciones de la base de datos
// =============================================================

#define IDX(k, i, j) ((size_t)(k) * N * TAREAS + (size_t)(i) * TAREAS + (j))

int leer_csv(const char *archivo, Escenarios *E)
{
    FILE *fp = fopen(archivo, "r");
    char linea[256];
    long filas = 0;

    if (fp == NULL) {
        printf("No se pudo abrir el archivo: %s\n", archivo);
        printf("Revisa que los CSV esten en la carpeta datos.\n");
        return 0;
    }

    size_t total = (size_t)K_MAX * N * TAREAS;
    E->u = (float *)malloc(total * sizeof(float));
    E->r = (float *)malloc(total * sizeof(float));
    E->exito = (float *)malloc(total * sizeof(float));
    E->dur = (short *)malloc(total * sizeof(short));
    E->falla = (short *)malloc(total * sizeof(short));
    E->K = 0;
    E->semilla_ini = -1;

    if (fgets(linea, sizeof(linea), fp) == NULL) { fclose(fp); return 0; }   // encabezado
    while (fgets(linea, sizeof(linea), fp) != NULL) {
        char *p = linea;
        int semilla = (int)strtol(p, &p, 10); p++;
        int robot   = (int)strtol(p, &p, 10); p++;
        int tarea   = (int)strtol(p, &p, 10); p++;
        float u     = strtof(p, &p); p++;
        float r     = strtof(p, &p); p++;
        int dur     = (int)strtol(p, &p, 10); p++;
        float ex    = strtof(p, &p); p++;
        int falla   = (int)strtol(p, &p, 10);

        if (E->semilla_ini < 0) E->semilla_ini = semilla;
        int k = semilla - E->semilla_ini;
        if (k + 1 > E->K) E->K = k + 1;

        size_t q = IDX(k, robot - 1, tarea - 1);
        E->u[q] = u; E->r[q] = r; E->exito[q] = ex;
        E->dur[q] = (short)dur; E->falla[q] = (short)falla;
        filas++;
    }
    fclose(fp);
    printf("Archivo %s: %ld filas, %d escenarios (semillas %d-%d)\n",
           archivo, filas, E->K, E->semilla_ini, E->semilla_ini + E->K - 1);
    return 1;
}

void liberar(Escenarios *E)
{
    free(E->u); free(E->r); free(E->exito); free(E->dur); free(E->falla);
}

// =============================================================
// Simulador de la flota (un escenario)
// estados: 0 libre, 1 trabaja solo, 2 espera ayuda, 3 en falla, 4 atendido
// =============================================================

void simular_escenario(const Escenarios *E, int k, int regla, const double *w,
                       long *S_out, long *H_out, long *F_out)
{
    int sig[N] = {0}, est[N] = {0}, resto[N] = {0}, espera[N] = {0}, ok[N] = {0}, llegada[N] = {0};
    unsigned long long azar = 88172645463325252ULL + 7919ULL * (unsigned long long)(k + 1);   // regla Random
    float ut[N] = {0}, rt[N] = {0}, ext[N] = {0};
    int dt[N] = {0}, ft[N] = {0};
    int humano[M], h_resto[M] = {0}, h_reinicio[M] = {0};
    long S = 0, H = 0, F = 0;

    for (int m = 0; m < M; m++) humano[m] = -1;

    for (int t = 0; t < T; t++) {

        // Paso 1: los robots libres toman su siguiente tarea y deciden si piden ayuda
        for (int i = 0; i < N; i++) {
            if (est[i] == 0 && sig[i] < TAREAS) {
                size_t q = IDX(k, i, sig[i]);
                sig[i]++;
                ut[i] = E->u[q]; rt[i] = E->r[q]; ext[i] = E->exito[q];
                dt[i] = E->dur[q]; ft[i] = E->falla[q];
                if (ut[i] >= THETA || rt[i] >= THETA) { est[i] = 2; espera[i] = 0; llegada[i] = t; }
                else { est[i] = 1; resto[i] = dt[i]; ok[i] = ext[i] > ut[i]; }
            }
        }

        // Paso 2: cada operador libre toma un robot (fallas primero, luego la mayor prioridad)
        for (int m = 0; m < M; m++) {
            if (humano[m] >= 0) continue;
            int elegido = -1;
            for (int i = 0; i < N; i++) if (est[i] == 3) { elegido = i; break; }
            int es_falla = elegido >= 0;
            if (!es_falla && regla != REGLA_CONSTRAINT) {
                double mejor = -HUGE_VAL;
                for (int i = 0; i < N; i++) {
                    if (est[i] != 2) continue;
                    double P;
                    if (regla == REGLA_PESOS) {
                        double v = espera[i] / (double)W_MAX; if (v > 1.0) v = 1.0;
                        P = w[0] * ut[i] + w[1] * rt[i] + w[2] * v;
                    } else if (regla == REGLA_CUR) {          // C.U.R.: U antes que R
                        P = (ut[i] >= THETA) ? 2.0 + ut[i] : rt[i];
                    } else if (regla == REGLA_UC) {           // solo incertidumbre
                        P = ut[i];
                    } else if (regla == REGLA_FIFO) {         // orden de llegada
                        P = -(double)llegada[i];
                    } else {                                   // Random
                        azar ^= azar << 13; azar ^= azar >> 7; azar ^= azar << 17;
                        P = (azar >> 11) * (1.0 / 9007199254740992.0);
                    }
                    if (P > mejor) { mejor = P; elegido = i; }
                }
            }
            if (elegido < 0) break;
            humano[m] = elegido;
            h_resto[m] = es_falla ? T_R : T_T;
            h_reinicio[m] = es_falla;
            est[elegido] = 4;
        }

        // Paso 3: avance de los robots
        for (int i = 0; i < N; i++) {
            if (est[i] == 1) {
                if (--resto[i] <= 0) { S += ok[i]; est[i] = 0; }
            } else if (est[i] == 2) {
                espera[i]++;
                if (espera[i] >= ft[i]) { est[i] = 3; F++; }                 // falla mientras espera
                else if (espera[i] >= W_MAX) {                               // se cansa de esperar
                    est[i] = 1; resto[i] = dt[i]; ok[i] = ext[i] > ut[i];
                }
            }
        }

        // Paso 4: trabajo de los operadores
        for (int m = 0; m < M; m++) {
            if (humano[m] < 0) continue;
            H++;
            if (--h_resto[m] <= 0) {
                if (!h_reinicio[m]) S++;              // con ayuda la tarea sale bien
                est[humano[m]] = 0;
                humano[m] = -1;
            }
        }
    }
    *S_out = S; *H_out = H; *F_out = F;
}

// Pesos normalizados: w~_j = |w_j| / suma |w|
void pesos_norm(const double *w, double *wn)
{
    double s = fabs(w[0]) + fabs(w[1]) + fabs(w[2]);
    for (int j = 0; j < NVAR; j++) wn[j] = (s > 0) ? fabs(w[j]) / s : 1.0 / 3.0;
}

// ROHE promedio (y fallas promedio) sobre todos los escenarios
double rohe_promedio(const Escenarios *E, int regla, const double *w, double *fallas_media)
{
    double wn[NVAR], suma = 0.0, suma_f = 0.0;
    long S, H, F;
    pesos_norm(w, wn);
    for (int k = 0; k < E->K; k++) {
        simular_escenario(E, k, regla, wn, &S, &H, &F);
        suma += ((double)M / N) * S / (1.0 + H);
        suma_f += F;
    }
    if (fallas_media) *fallas_media = suma_f / E->K;
    return suma / E->K;
}

// ROHE, fallas y tareas promedio de una regla
void evaluar_regla(const Escenarios *E, int regla, const double *w, double *rohe, double *fallas, double *tareas)
{
    double wn[NVAR], sr = 0.0, sf = 0.0, ss = 0.0;
    long S, H, F;
    pesos_norm(w, wn);
    for (int k = 0; k < E->K; k++) {
        simular_escenario(E, k, regla, wn, &S, &H, &F);
        sr += ((double)M / N) * S / (1.0 + H); sf += F; ss += S;
    }
    *rohe = sr / E->K; *fallas = sf / E->K; *tareas = ss / E->K;
}

// Fallas de cada escenario con una regla (para la prueba de Wilcoxon)
void fallas_por_escenario(const Escenarios *E, int regla, const double *w, double *fallas_k)
{
    double wn[NVAR];
    long S, H, F;
    pesos_norm(w, wn);
    for (int k = 0; k < E->K; k++) { simular_escenario(E, k, regla, wn, &S, &H, &F); fallas_k[k] = (double)F; }
}

// Prueba de rangos con signo de Wilcoxon (pareada, aproximación normal, p de dos colas)
static int cmp_abs(const void *a, const void *b)
{
    double x = fabs(*(const double *)a), y = fabs(*(const double *)b);
    return (x > y) - (x < y);
}

double wilcoxon_p(const double *x, const double *y, int n)
{
    double *d = (double *)malloc(sizeof(double) * n);
    int m = 0;
    for (int i = 0; i < n; i++) if (x[i] != y[i]) d[m++] = x[i] - y[i];
    if (m == 0) { free(d); return 1.0; }
    qsort(d, m, sizeof(double), cmp_abs);
    double w_mas = 0.0, empates = 0.0;
    for (int i = 0; i < m;) {
        int j = i;
        while (j + 1 < m && fabs(d[j + 1]) == fabs(d[i])) j++;
        double rango = (i + j + 2) / 2.0, t = j - i + 1;
        for (int q = i; q <= j; q++) if (d[q] > 0) w_mas += rango;
        empates += t * t * t - t;
        i = j + 1;
    }
    double media = m * (m + 1) / 4.0;
    double var = m * (m + 1) * (2.0 * m + 1) / 24.0 - empates / 48.0;
    double z = (w_mas - media) / sqrt(var);
    free(d);
    return erfc(fabs(z) / sqrt(2.0));
}

// Función objetivo: f(w) = -ROHE promedio
double f(const double *w)
{
    evaluaciones++;
    double v = -rohe_promedio(ESC_ACTUAL, REGLA_PESOS, w, NULL);
    if (TRAZA) fprintf(TRAZA, "%s,%s,%ld,%.8f\n", TRAZA_SEM, TRAZA_ALG, evaluaciones, -v);
    return v;
}

void imprimir_iter(const char *txt, int k, const double *x, double fx, double extra)
{
    if (!IMPRIMIR) return;
    double wn[NVAR]; pesos_norm(x, wn);
    printf("  Iteracion %2d  w~ = (%.3f, %.3f, %.3f)  ROHE = %.6f  %s = %.4g\n",
           k, wn[0], wn[1], wn[2], -fx, txt, extra);
}

// =============================================================
// Algoritmo 1: Hooke-Jeeves
// =============================================================

void exploratorio(const double *base, double fbase, double d, double *y, double *fy)
{
    double z[NVAR];
    memcpy(y, base, sizeof(double) * NVAR);
    *fy = fbase;
    for (int j = 0; j < NVAR; j++) {
        double pasos[2] = { +d, -d };
        for (int s = 0; s < 2; s++) {
            memcpy(z, y, sizeof(double) * NVAR);
            z[j] += pasos[s];
            double fz = f(z);
            if (fz < *fy) { memcpy(y, z, sizeof(double) * NVAR); *fy = fz; break; }
        }
    }
}

double hooke_jeeves(double *x, double delta, double beta, double eps)
{
    double fx = f(x), d = delta, y[NVAR], fy, xp[NVAR], z[NVAR], fz;
    int k = 0;

    // Paso 1: mientras el tamaño de paso sea mayor que la tolerancia
    while (d > eps) {
        // Paso 2: movimiento exploratorio alrededor de x
        exploratorio(x, fx, d, y, &fy);
        if (fy < fx) {
            // Paso 3: éxito -> movimientos de patrón
            while (1) {
                for (int j = 0; j < NVAR; j++) xp[j] = y[j] + (y[j] - x[j]);
                memcpy(x, y, sizeof(double) * NVAR); fx = fy;
                exploratorio(xp, f(xp), d, z, &fz);
                if (fz < fx) { memcpy(y, z, sizeof(double) * NVAR); fy = fz; }
                else break;
            }
        } else {
            // Paso 4: fracaso -> Delta = Delta / beta
            d = d / beta;
        }
        k++;
        imprimir_iter("Delta", k, x, fx, d);
    }
    return fx;
}

// =============================================================
// Algoritmo 2: Simplex de Nelder-Mead
// =============================================================

double nelder_mead(double *x0, double paso, double alfa, double gamma, double beta,
                   double sigma, double tol, int max_iter)
{
    double S[NVAR + 1][NVAR], F[NVAR + 1], c[NVAR], xr[NVAR], xe[NVAR], xc[NVAR];

    // Paso 1: simplex inicial
    for (int p = 0; p <= NVAR; p++) {
        memcpy(S[p], x0, sizeof(double) * NVAR);
        if (p > 0) S[p][p - 1] += paso;
        F[p] = f(S[p]);
    }

    for (int k = 1; k <= max_iter; k++) {
        // Paso 2: ordenar los vértices de mejor a peor (inserción, estable)
        for (int a = 1; a <= NVAR; a++) {
            double Fa = F[a], Sa[NVAR]; memcpy(Sa, S[a], sizeof(Sa));
            int b = a - 1;
            while (b >= 0 && F[b] > Fa) { F[b + 1] = F[b]; memcpy(S[b + 1], S[b], sizeof(Sa)); b--; }
            F[b + 1] = Fa; memcpy(S[b + 1], Sa, sizeof(Sa));
        }
        // Paso 3: criterio de paro por el tamaño del simplex
        double tam = 0.0;
        for (int p = 0; p <= NVAR; p++) {
            double s2 = 0.0;
            for (int j = 0; j < NVAR; j++) s2 += (S[p][j] - S[0][j]) * (S[p][j] - S[0][j]);
            if (sqrt(s2) > tam) tam = sqrt(s2);
        }
        imprimir_iter("tamano", k, S[0], F[0], tam);
        if (tam < 0.01 || (F[NVAR] - F[0] < tol && tam < 0.05)) break;

        // Paso 4: centroide de los mejores vértices
        for (int j = 0; j < NVAR; j++) {
            c[j] = 0.0;
            for (int p = 0; p < NVAR; p++) c[j] += S[p][j];
            c[j] /= NVAR;
        }
        // Paso 5: reflexión
        for (int j = 0; j < NVAR; j++) xr[j] = c[j] + alfa * (c[j] - S[NVAR][j]);
        double fr = f(xr);
        if (fr < F[0]) {
            // Paso 6: expansión
            for (int j = 0; j < NVAR; j++) xe[j] = c[j] + gamma * (xr[j] - c[j]);
            double fe = f(xe);
            if (fe < fr) { memcpy(S[NVAR], xe, sizeof(xe)); F[NVAR] = fe; }
            else { memcpy(S[NVAR], xr, sizeof(xr)); F[NVAR] = fr; }
        } else if (fr < F[NVAR - 1]) {
            memcpy(S[NVAR], xr, sizeof(xr)); F[NVAR] = fr;
        } else {
            // Paso 7: contracción
            for (int j = 0; j < NVAR; j++) xc[j] = c[j] + beta * (S[NVAR][j] - c[j]);
            double fc = f(xc);
            if (fc < F[NVAR]) { memcpy(S[NVAR], xc, sizeof(xc)); F[NVAR] = fc; }
            else {
                // Paso 8: reducción hacia el mejor vértice
                for (int p = 1; p <= NVAR; p++) {
                    for (int j = 0; j < NVAR; j++) S[p][j] = S[0][j] + sigma * (S[p][j] - S[0][j]);
                    F[p] = f(S[p]);
                }
            }
        }
    }
    int mejor = 0;
    for (int p = 1; p <= NVAR; p++) if (F[p] < F[mejor]) mejor = p;
    memcpy(x0, S[mejor], sizeof(double) * NVAR);
    return F[mejor];
}

// =============================================================
// Búsqueda lineal: sección dorada sobre g(l) = f(x + l*d)
// =============================================================

double LINEA_X[NVAR], LINEA_D[NVAR];

double g_linea(double l)
{
    double z[NVAR];
    for (int j = 0; j < NVAR; j++) z[j] = LINEA_X[j] + l * LINEA_D[j];
    return f(z);
}

double seccion_dorada(double a, double b, double eps)
{
    double rho = 0.618;
    double l1 = b - rho * (b - a), l2 = a + rho * (b - a);
    double g1 = g_linea(l1), g2 = g_linea(l2);
    while (b - a > eps) {
        if (g1 < g2) {
            b = l2; l2 = l1; g2 = g1;
            l1 = b - rho * (b - a); g1 = g_linea(l1);
        } else {
            a = l1; l1 = l2; g1 = g2;
            l2 = a + rho * (b - a); g2 = g_linea(l2);
        }
    }
    return (a + b) / 2.0;
}

// =============================================================
// Algoritmo 3: Direcciones conjugadas de Powell con sección dorada
// =============================================================

double powell(double *x, double a, double b, int ciclos)
{
    double fx = f(x), D[NVAR][NVAR] = {{0}}, x_ini[NVAR], xn[NVAR], nueva[NVAR];
    for (int j = 0; j < NVAR; j++) D[j][j] = 1.0;

    for (int k = 1; k <= ciclos; k++) {
        double f_ini = fx;
        memcpy(x_ini, x, sizeof(x_ini));

        // Paso 1: búsqueda lineal en cada dirección
        for (int dd = 0; dd < NVAR; dd++) {
            memcpy(LINEA_X, x, sizeof(LINEA_X)); memcpy(LINEA_D, D[dd], sizeof(LINEA_D));
            double lam = seccion_dorada(a, b, 0.01);
            for (int j = 0; j < NVAR; j++) xn[j] = x[j] + lam * D[dd][j];
            double fn = f(xn);
            if (fn < fx) { memcpy(x, xn, sizeof(xn)); fx = fn; }
        }
        // Paso 2: nueva dirección conjugada x - x_ini
        double norma = 0.0;
        for (int j = 0; j < NVAR; j++) { nueva[j] = x[j] - x_ini[j]; norma += nueva[j] * nueva[j]; }
        norma = sqrt(norma);
        if (norma > 1e-9) {
            for (int j = 0; j < NVAR; j++) nueva[j] /= norma;
            memcpy(LINEA_X, x, sizeof(LINEA_X)); memcpy(LINEA_D, nueva, sizeof(LINEA_D));
            double lam = seccion_dorada(a, b, 0.01);
            for (int j = 0; j < NVAR; j++) xn[j] = x[j] + lam * nueva[j];
            double fn = f(xn);
            if (fn < fx) { memcpy(x, xn, sizeof(xn)); fx = fn; }
            // Paso 3: se descarta la dirección más vieja y entra la nueva
            for (int dd = 0; dd < NVAR - 1; dd++) memcpy(D[dd], D[dd + 1], sizeof(D[dd]));
            memcpy(D[NVAR - 1], nueva, sizeof(nueva));
        }
        imprimir_iter("ciclo", k, x, fx, k);
        // Paso 4: sin mejora en el ciclo -> termina
        if (fx >= f_ini) break;
    }
    return fx;
}

// =============================================================
// Algoritmo 4: Cauchy (descenso más pronunciado) con gradiente numérico
// =============================================================

void gradiente_central(const double *x, double h, double *g)
{
    double xm[NVAR], xp[NVAR];
    for (int j = 0; j < NVAR; j++) {
        memcpy(xp, x, sizeof(xp)); memcpy(xm, x, sizeof(xm));
        xp[j] += h; xm[j] -= h;
        g[j] = (f(xp) - f(xm)) / (2.0 * h);
    }
}

double cauchy(double *x, double h, double eps, int max_iter, double alfa_max)
{
    double fx = f(x), g[NVAR], d[NVAR], xn[NVAR];
    for (int k = 1; k <= max_iter; k++) {
        // Paso 1: gradiente por diferencias centrales
        gradiente_central(x, h, g);
        double ng = sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]);
        imprimir_iter("||grad||", k, x, fx, ng);
        // Paso 2: criterio de paro
        if (ng < eps) { printf("  gradiente ~ 0: el metodo se detiene\n"); break; }
        // Paso 3: dirección de descenso y paso alfa* por sección dorada
        for (int j = 0; j < NVAR; j++) d[j] = -g[j] / ng;
        memcpy(LINEA_X, x, sizeof(LINEA_X)); memcpy(LINEA_D, d, sizeof(LINEA_D));
        double alfa = seccion_dorada(0.0, alfa_max, 0.01);
        for (int j = 0; j < NVAR; j++) xn[j] = x[j] + alfa * d[j];
        double fn = f(xn);
        // Paso 4: aceptar si mejora
        if (fn < fx) { memcpy(x, xn, sizeof(xn)); fx = fn; }
        else { printf("  sin mejora: el metodo se detiene\n"); break; }
    }
    return fx;
}

// =============================================================
// Programa principal
// =============================================================

int main(int argc, char *argv[])
{
    const char *archivos[3] = { "datos/E1_escenarios_semillas_1-1000.csv",
                                "datos/E1_escenarios_semillas_1001-2000.csv",
                                "datos/E1_escenarios_semillas_2001-3000.csv" };
    const char *etiquetas[3] = { "1-1000", "1001-2000", "2001-3000" };
    const char *nombres[5] = { "Hooke-Jeeves", "Nelder-Mead", "Powell + seccion dorada",
                               "Cauchy h=1e-4", "Cauchy h=0.25" };
    Resultado R[15];
    int nres = 0;
    double x0[NVAR], iguales[NVAR] = { 1, 1, 1 };
    Escenarios E, VAL;

    printf("Experimento 1: Optimizacion de los pesos de la funcion de prioridad.\n");
    printf("Algoritmos: Hooke-Jeeves, Nelder-Mead, Powell + seccion dorada y Cauchy.\n\n");

    // Paso 1
    // Preguntar al usuario el punto inicial.
    int interactivo = (argc < 4);
    if (!interactivo) {
        for (int j = 0; j < NVAR; j++) x0[j] = atof(argv[j + 1]);
    } else {
        printf("Introduce tu punto inicial w1 w2 w3 (ej. 1 1 1): ");
        if (scanf("%lf %lf %lf", &x0[0], &x0[1], &x0[2]) != 3) { x0[0] = x0[1] = x0[2] = 1.0; }
    }
    printf("\nPunto inicial: (%g, %g, %g)\n\n", x0[0], x0[1], x0[2]);

    // Paso 2
    // Leer los escenarios de validación.
    if (!leer_csv("datos/E1_escenarios_semillas_10001-11000.csv", &VAL)) return 1;
    double fallas_cur, fallas_ig;
    double rohe_cur_val = rohe_promedio(&VAL, REGLA_CUR, iguales, &fallas_cur);
    {
        const char *rn[6] = { "C.U.R.", "U.C.", "Random", "Constraint (C)", "FIFO", "Pesos iguales" };
        const int ri[6] = { REGLA_CUR, REGLA_UC, REGLA_RANDOM, REGLA_CONSTRAINT, REGLA_FIFO, REGLA_PESOS };
        FILE *fr = fopen("resultados/E1_tabla_reglas.csv", "w");
        if (fr) fprintf(fr, "regla,rohe_val,fallas_val,tareas_val,mejora_rohe_vs_CUR_pct,cambio_fallas_vs_CUR_pct\n");
        double ro_cur = 0, fa_cur = 0;
        for (int q = 0; q < 6; q++) {
            double ro, fa, ta;
            evaluar_regla(&VAL, ri[q], iguales, &ro, &fa, &ta);
            if (q == 0) { ro_cur = ro; fa_cur = fa; }
            double dro = 100.0 * (ro / ro_cur - 1.0), dfa = 100.0 * (fa / fa_cur - 1.0);
            printf("Validacion %-16s ROHE = %.6f (%+.2f%% vs CUR)  fallas = %.3f (%+.1f%% vs CUR)  tareas = %.2f\n", rn[q], ro, dro, fa, dfa, ta);
            if (fr) fprintf(fr, "%s,%.8f,%.4f,%.3f,%.4f,%.4f\n", rn[q], ro, fa, ta, dro, dfa);
        }
        if (fr) fclose(fr);
    }
    TRAZA = fopen("resultados/E1_convergencia.csv", "w");
    if (TRAZA) fprintf(TRAZA, "semillas,algoritmo,evaluacion,rohe\n");
    FILE *malla = fopen("resultados/E1_malla.csv", "w");
    if (malla) fprintf(malla, "semillas,w1,w2,w3,rohe\n");
    double rohe_ig_val = rohe_promedio(&VAL, REGLA_PESOS, iguales, &fallas_ig);
    double *fallas_cur_k = (double *)malloc(sizeof(double) * VAL.K), *fallas_opt_k = (double *)malloc(sizeof(double) * VAL.K);
    fallas_por_escenario(&VAL, REGLA_CUR, iguales, fallas_cur_k);
    printf("Validacion: C.U.R. ROHE = %.6f (fallas %.3f); pesos iguales ROHE = %.6f (fallas %.3f)\n\n",
           rohe_cur_val, fallas_cur, rohe_ig_val, fallas_ig);

    // Paso 3
    // Para cada juego de semillas, correr los 4 algoritmos.
    for (int s = 0; s < 3; s++) {
        if (!leer_csv(archivos[s], &E)) return 1;
        ESC_ACTUAL = &E;
        double rohe_ig = rohe_promedio(&E, REGLA_PESOS, iguales, NULL);
        printf("ROHE con pesos iguales (entrenamiento): %.6f\n", rohe_ig);

        for (int a = 0; a < 5; a++) {
            double x[NVAR], fx;
            memcpy(x, x0, sizeof(x));
            evaluaciones = 0;
            clock_t t0 = clock();
            printf("\n--- %s | semillas %s ---\n", nombres[a], etiquetas[s]);
            strcpy(TRAZA_ALG, nombres[a]); strcpy(TRAZA_SEM, etiquetas[s]);

            if (a == 0) fx = hooke_jeeves(x, 0.5, 2.0, 0.01);
            else if (a == 1) fx = nelder_mead(x, 0.5, 1.0, 2.0, 0.5, 0.5, 1e-6, 100);
            else if (a == 2) fx = powell(x, -1.0, 1.0, 5);
            else if (a == 3) fx = cauchy(x, 1e-4, 1e-8, 15, 1.0);
            else fx = cauchy(x, 0.25, 1e-8, 15, 1.0);

            Resultado *r = &R[nres++];
            strcpy(r->nombre, nombres[a]); strcpy(r->semillas, etiquetas[s]);
            pesos_norm(x, r->w);
            r->rohe_ent = -fx;
            r->mejora_iguales = 100.0 * (r->rohe_ent / rohe_ig - 1.0);
            r->evals = evaluaciones;
            r->segundos = (double)(clock() - t0) / CLOCKS_PER_SEC;
            r->rohe_val = rohe_promedio(&VAL, REGLA_PESOS, r->w, &r->fallas_val);
            r->mejora_cur = 100.0 * (r->rohe_val / rohe_cur_val - 1.0);
            r->menos_fallas_cur = 100.0 * (fallas_cur - r->fallas_val) / fallas_cur;
            fallas_por_escenario(&VAL, REGLA_PESOS, r->w, fallas_opt_k);
            r->p_wilcoxon_cur = wilcoxon_p(fallas_opt_k, fallas_cur_k, VAL.K);

            printf("El optimo es: w~ = (%.4f, %.4f, %.4f)\n", r->w[0], r->w[1], r->w[2]);
            printf("ROHE: %.6f\n", r->rohe_ent);
            printf("Evaluaciones: %ld\n", r->evals);
        }
        // Malla del símplex (paso 0.05) para las gráficas
        if (malla) {
            printf("Calculando la malla del simplex (231 puntos)...\n");
            for (int i = 0; i <= 20; i++) for (int j = 0; i + j <= 20; j++) {
                double wm[NVAR] = { i * 0.05, j * 0.05, 1.0 - (i + j) * 0.05 };
                if (wm[2] < 0) wm[2] = 0;
                fprintf(malla, "%s,%.2f,%.2f,%.2f,%.8f\n", etiquetas[s], wm[0], wm[1], wm[2],
                        rohe_promedio(&E, REGLA_PESOS, wm, NULL));
            }
        }
        liberar(&E);
        printf("\n");
    }

    // Paso 4
    // Tabla del Experimento 1.
    FILE *out = fopen("resultados/E1_tabla_resultados.csv", "w");
    if (out) fprintf(out, "semillas,algoritmo,w1_u,w2_r,w3_v,rohe_ent,mejora_ent_vs_iguales_pct,rohe_val,mejora_val_vs_CUR_pct,fallas_val,evaluaciones,segundos,pct_menos_fallas_vs_CUR,p_wilcoxon_vs_CUR\n");

    printf("\n=====================================================================================================================\n");
    printf("TABLA DEL EXPERIMENTO 1 (inicio w0 = (%g, %g, %g); validacion: semillas 10001-11000)\n", x0[0], x0[1], x0[2]);
    printf("=====================================================================================================================\n");
    printf("%-10s %-24s %7s %7s %7s %10s %9s %10s %9s %8s %8s %10s %6s %8s\n",
           "Semillas", "Algoritmo", "w1(u)", "w2(r)", "w3(v)", "ROHE ent", "%vs ig.", "ROHE val", "%vs CUR", "Fallas", "-%CUR", "p(CUR)", "Evals", "Tiempo");
    printf("---------------------------------------------------------------------------------------------------------------------\n");
    for (int i = 0; i < nres; i++) {
        Resultado *r = &R[i];
        printf("%-10s %-24s %7.4f %7.4f %7.4f %10.6f %+8.2f%% %10.6f %+8.2f%% %8.3f %7.1f%% %10.2e %6ld %7.2fs\n",
               r->semillas, r->nombre, r->w[0], r->w[1], r->w[2], r->rohe_ent, r->mejora_iguales,
               r->rohe_val, r->mejora_cur, r->fallas_val, r->menos_fallas_cur, r->p_wilcoxon_cur, r->evals, r->segundos);
        if (out) fprintf(out, "%s,%s,%.4f,%.4f,%.4f,%.8f,%.4f,%.8f,%.4f,%.3f,%ld,%.2f,%.3f,%.3e\n",
                         r->semillas, r->nombre, r->w[0], r->w[1], r->w[2], r->rohe_ent, r->mejora_iguales,
                         r->rohe_val, r->mejora_cur, r->fallas_val, r->evals, r->segundos, r->menos_fallas_cur, r->p_wilcoxon_cur);
    }
    printf("---------------------------------------------------------------------------------------------------------------------\n");
    printf("Referencias en validacion: C.U.R. ROHE = %.6f, fallas = %.3f | pesos iguales ROHE = %.6f, fallas = %.3f\n",
           rohe_cur_val, fallas_cur, rohe_ig_val, fallas_ig);

    // Paso 5
    // Promedio y desviación estándar de los pesos entre las 3 semillas.
    printf("\nPromedio (desviacion estandar) de los pesos en las 3 semillas:\n");
    for (int a = 0; a < 5; a++) {
        double m[NVAR] = { 0 }, de[NVAR] = { 0 };
        for (int s = 0; s < 3; s++) for (int j = 0; j < NVAR; j++) m[j] += R[s * 5 + a].w[j] / 3.0;
        for (int s = 0; s < 3; s++) for (int j = 0; j < NVAR; j++) de[j] += pow(R[s * 5 + a].w[j] - m[j], 2) / 2.0;
        printf("%-24s w1 = %.3f (%.3f)  w2 = %.3f (%.3f)  w3 = %.3f (%.3f)\n", nombres[a],
               m[0], sqrt(de[0]), m[1], sqrt(de[1]), m[2], sqrt(de[2]));
    }
    if (out) { fclose(out); printf("\nTabla guardada en resultados/E1_tabla_resultados.csv\n"); }
    if (TRAZA) fclose(TRAZA);
    if (malla) fclose(malla);

    liberar(&VAL);
    if (interactivo) {
        printf("\nPresiona Enter para salir...");
        getchar(); getchar();
    }
    return 0;
}
