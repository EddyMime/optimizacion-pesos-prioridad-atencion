// =============================================================
// Experimento 2: Pesos optimizados contra las reglas de Fleet-DAgger
//                (C.U.R., U.C., Random, Constraint) y ThriftyDAgger (FIFO)
// Algoritmos: Hooke-Jeeves, Nelder-Mead, Powell + sección dorada
//             y Cauchy (descenso más pronunciado, gradiente numérico)
// Realizado por: Edwin Baruch Zamora Carmona
// Instituto de Investigaciones en Inteligencia Artificial,
// Universidad Veracruzana, Xalapa, Veracruz 91097, México.
// 14/12/2026
// Función evaluada: f(w) = -(1/K) * suma_k ROHE_k(w)
//   Prioridad:  P_i = w1*u_i + w2*r_i + w3*v_i   (pesos normalizados)
//   ROHE_k   =  (M/N) * S_k / (1 + H_k/100)   (tiempo humano en cientos de pasos)
// Parámetros de Fleet-DAgger (Hoque et al., CoRL 2022):
//   N = 100 robots, M = 10 humanos, T = 10000 pasos, t_T = 5, t_R = 5
// Datos: el programa genera cada escenario a partir de su semilla
//        (u, r, éxito ~ U(0,1); duración 20-60; falla geométrica 0.02*r)
//   Entrenamiento: semillas 1-1000, 1001-2000, 2001-3000
//   Validación:    semillas 10001-11000
// Uso: Experimento2.exe [w1 w2 w3] [K]   (K = escenarios por juego, 1000 por defecto)
// Salida: resultados/E2_tabla_algoritmos.csv, resultados/E2_tabla_reglas.csv,
//         E2_convergencia.csv (cada evaluación) y E2_malla.csv (para las gráficas)
// =============================================================

#define _CRT_SECURE_NO_WARNINGS

// Librerias
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <time.h>
#include <stdint.h>
#ifdef _OPENMP
#include <omp.h>
#endif

// Parámetros del simulador (Experimento 2: Fleet-DAgger)
#define N         100     // robots
#define M         10      // operadores humanos
#define T         10000   // pasos de simulación
#define TAREAS    600     // tareas por robot (de sobra para T = 10000)
#define T_T       5       // tiempo mínimo de teleoperación
#define T_R       5       // tiempo de reinicio duro
#define W_MAX     40      // espera máxima antes de seguir solo
#define THETA     0.85    // umbral para pedir ayuda
#define P_FALLA   0.02    // probabilidad base de falla por paso de espera (x r)
#define ESCALA_H  100.0   // tiempo humano en cientos de pasos
#define K_MAX     1000    // escenarios por juego de semillas
#define NVAR      3       // número de pesos (w1, w2, w3)

#define IMPRIMIR 1        // 1 = imprime cada iteración, 0 = solo el resumen

// Reglas de prioridad
#define REGLA_PESOS     0
#define REGLA_CUR       1
#define REGLA_UC        2
#define REGLA_FIFO      3
#define REGLA_RANDOM    4
#define REGLA_CONSTRAINT 5

// Evaluaciones
long evaluaciones = 0;

// Registro de convergencia: cada evaluación de f(w) se guarda en un CSV
FILE *TRAZA = NULL;
char TRAZA_ALG[40] = "", TRAZA_SEM[20] = "";
#define K_MALLA 50    // escenarios por punto de la malla del símplex (solo para la gráfica)

// Juego de escenarios con el que se evalúa f(w)
int SEMILLA_INI = 1;
int K_ESC = K_MAX;

// Resultado de cada algoritmo
typedef struct {
    char nombre[40];
    char semillas[20];
    double w[NVAR];
    double rohe_ent, mejora_iguales;
    double rohe_val, fallas_val, tareas_val;
    double menos_fallas[6], p_wilcoxon_cur;
    long evals;
    double segundos;
} Resultado;

// =============================================================
// Generador de números aleatorios (xoshiro256** con semilla splitmix64)
// =============================================================

typedef struct { uint64_t s[4]; } Azar;

static uint64_t splitmix64(uint64_t *x)
{
    uint64_t z = (*x += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static void azar_semilla(Azar *a, uint64_t semilla)
{
    for (int i = 0; i < 4; i++) a->s[i] = splitmix64(&semilla);
}

static uint64_t rotl(uint64_t x, int k) { return (x << k) | (x >> (64 - k)); }

static uint64_t azar_u64(Azar *a)
{
    uint64_t *s = a->s, r = rotl(s[1] * 5, 7) * 9, t = s[1] << 17;
    s[2] ^= s[0]; s[3] ^= s[1]; s[1] ^= s[2]; s[0] ^= s[3]; s[2] ^= t; s[3] = rotl(s[3], 45);
    return r;
}

// U(0,1) con 53 bits
static double azar_uniforme(Azar *a) { return (azar_u64(a) >> 11) * (1.0 / 9007199254740992.0); }

// =============================================================
// Datos de un escenario (se generan a partir de su semilla)
// =============================================================

typedef struct {
    float u[N][TAREAS], r[N][TAREAS], exito[N][TAREAS];
    short dur[N][TAREAS], falla[N][TAREAS];
} Escenario;

void generar_escenario(int semilla, Escenario *E)
{
    Azar a;
    azar_semilla(&a, (uint64_t)semilla);
    for (int i = 0; i < N; i++) {
        for (int j = 0; j < TAREAS; j++) {
            double u = azar_uniforme(&a), r = azar_uniforme(&a);
            int dur = 20 + (int)(azar_uniforme(&a) * 41.0);            // 20 a 60
            double ex = azar_uniforme(&a);
            double p = P_FALLA * r, U = azar_uniforme(&a);
            long fa = (p > 1e-12) ? (long)ceil(log(1.0 - U) / log(1.0 - p)) : 30000;  // geométrica
            if (fa < 1) fa = 1;
            if (fa > 30000) fa = 30000;
            E->u[i][j] = (float)u; E->r[i][j] = (float)r; E->exito[i][j] = (float)ex;
            E->dur[i][j] = (short)dur; E->falla[i][j] = (short)fa;
        }
    }
}

// =============================================================
// Simulador de la flota (un escenario)
// estados: 0 libre, 1 trabaja solo, 2 espera ayuda, 3 en falla, 4 atendido
// =============================================================

void simular_escenario(const Escenario *E, int semilla, int regla, const double *w,
                       long *S_out, long *H_out, long *F_out)
{
    int sig[N] = {0}, est[N] = {0}, resto[N] = {0}, espera[N] = {0}, ok[N] = {0}, llegada[N] = {0};
    float ut[N] = {0}, rt[N] = {0}, ext[N] = {0};
    int dt[N] = {0}, ft[N] = {0};
    int humano[M], h_resto[M] = {0}, h_reinicio[M] = {0};
    double clave[N];
    long S = 0, H = 0, F = 0;
    Azar azar_regla;                       // solo para la regla Random
    azar_semilla(&azar_regla, (uint64_t)semilla * 7919ULL + 17ULL);

    for (int m = 0; m < M; m++) humano[m] = -1;

    for (int t = 0; t < T; t++) {

        // Paso 1: los robots libres toman su siguiente tarea y deciden si piden ayuda
        for (int i = 0; i < N; i++) {
            if (est[i] == 0 && sig[i] < TAREAS) {
                int j = sig[i]++;
                ut[i] = E->u[i][j]; rt[i] = E->r[i][j]; ext[i] = E->exito[i][j];
                dt[i] = E->dur[i][j]; ft[i] = E->falla[i][j];
                if (ut[i] >= THETA || rt[i] >= THETA) { est[i] = 2; espera[i] = 0; llegada[i] = t; }
                else { est[i] = 1; resto[i] = dt[i]; ok[i] = ext[i] > ut[i]; }
            }
        }

        // Paso 2: los operadores libres toman robots (fallas primero, luego la mayor prioridad)
        int libres = 0;
        for (int m = 0; m < M; m++) libres += humano[m] < 0;
        if (libres > 0) {
            int elegidos[M], nel = 0;
            for (int i = 0; i < N && nel < libres; i++) if (est[i] == 3) elegidos[nel++] = i;
            if (nel < libres && regla != REGLA_CONSTRAINT) {
                for (int i = 0; i < N; i++) {
                    if (est[i] != 2) { clave[i] = -HUGE_VAL; continue; }
                    double v = espera[i] / (double)W_MAX; if (v > 1.0) v = 1.0;
                    if (regla == REGLA_PESOS)     clave[i] = w[0] * ut[i] + w[1] * rt[i] + w[2] * v;
                    else if (regla == REGLA_CUR)  clave[i] = (ut[i] >= THETA) ? 2.0 + ut[i] : rt[i];
                    else if (regla == REGLA_UC)   clave[i] = ut[i];
                    else if (regla == REGLA_FIFO) clave[i] = -(double)llegada[i];
                    else                          clave[i] = azar_uniforme(&azar_regla);
                }
                while (nel < libres) {                  // el de mayor clave; empate -> menor índice
                    int mejor = -1; double cm = -HUGE_VAL;
                    for (int i = 0; i < N; i++) if (clave[i] > cm) { cm = clave[i]; mejor = i; }
                    if (mejor < 0) break;
                    elegidos[nel++] = mejor; clave[mejor] = -HUGE_VAL;
                }
            }
            int e = 0;
            for (int m = 0; m < M && e < nel; m++) {
                if (humano[m] >= 0) continue;
                int i = elegidos[e++], es_falla = est[i] == 3;
                humano[m] = i; h_resto[m] = es_falla ? T_R : T_T; h_reinicio[m] = es_falla;
                est[i] = 4;
            }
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
                if (!h_reinicio[m]) S++;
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

// Simula K escenarios (semillas ini..ini+K-1). Guarda ROHE, fallas y tareas por escenario.
double evaluar_juego(int semilla_ini, int K, int regla, const double *w,
                     double *rohe_k, double *fallas_k, double *tareas_k)
{
    double wn[NVAR];
    pesos_norm(w, wn);
    double *rk = rohe_k ? rohe_k : (double *)malloc(sizeof(double) * K);

    #pragma omp parallel
    {
        Escenario *E = (Escenario *)malloc(sizeof(Escenario));
        #pragma omp for schedule(dynamic, 2)
        for (int k = 0; k < K; k++) {
            long S, H, F;
            generar_escenario(semilla_ini + k, E);
            simular_escenario(E, semilla_ini + k, regla, wn, &S, &H, &F);
            rk[k] = ((double)M / N) * S / (1.0 + H / ESCALA_H);
            if (fallas_k) fallas_k[k] = (double)F;
            if (tareas_k) tareas_k[k] = (double)S;
        }
        free(E);
    }
    double suma = 0.0;
    for (int k = 0; k < K; k++) suma += rk[k];          // suma en orden: mismo resultado con cualquier número de hilos
    if (!rohe_k) free(rk);
    return suma / K;
}

// Función objetivo: f(w) = -ROHE promedio
double f(const double *w)
{
    evaluaciones++;
    double v = -evaluar_juego(SEMILLA_INI, K_ESC, REGLA_PESOS, w, NULL, NULL, NULL);
    if (TRAZA) { fprintf(TRAZA, "%s,%s,%ld,%.8f\n", TRAZA_SEM, TRAZA_ALG, evaluaciones, -v); fflush(TRAZA); }
    return v;
}

void imprimir_iter(const char *txt, int k, const double *x, double fx, double extra)
{
    if (!IMPRIMIR) return;
    double wn[NVAR]; pesos_norm(x, wn);
    printf("  Iteracion %2d  w~ = (%.3f, %.3f, %.3f)  ROHE = %.6f  %s = %.4g\n",
           k, wn[0], wn[1], wn[2], -fx, txt, extra);
    fflush(stdout);
}

// =============================================================
// Prueba de rangos con signo de Wilcoxon (pareada, aproximación normal)
// =============================================================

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
    return erfc(fabs(z) / sqrt(2.0));                    // p de dos colas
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
    const int inicios[3] = { 1, 1001, 2001 };
    const int VAL_INI = 10001;
    const char *nombres[5] = { "Hooke-Jeeves", "Nelder-Mead", "Powell + seccion dorada",
                               "Cauchy h=1e-4", "Cauchy h=0.25" };
    const char *reglas_nom[6] = { "C.U.R. (Fleet-DAgger)", "Fleet-EnsembleDAgger (U.C.)", "Random",
                                  "Constraint (C)", "FIFO (ThriftyDAgger)", "Pesos iguales" };
    const int reglas_id[6] = { REGLA_CUR, REGLA_UC, REGLA_RANDOM, REGLA_CONSTRAINT, REGLA_FIFO, REGLA_PESOS };
    Resultado R[15];
    int nres = 0;
    double x0[NVAR] = { 1, 1, 1 }, iguales[NVAR] = { 1, 1, 1 };

    printf("Experimento 2: Pesos optimizados contra las reglas de Fleet-DAgger.\n");
    printf("Algoritmos: Hooke-Jeeves, Nelder-Mead, Powell + seccion dorada y Cauchy.\n");
    printf("Parametros: N = %d, M = %d, T = %d, t_T = %d, t_R = %d, theta = %.2f\n\n", N, M, T, T_T, T_R, THETA);

    // Paso 1
    // Punto inicial y número de escenarios por juego.
    int interactivo = (argc < 4);
    if (!interactivo) {
        for (int j = 0; j < NVAR; j++) x0[j] = atof(argv[j + 1]);
        if (argc >= 5) K_ESC = atoi(argv[4]);
    } else {
        printf("Introduce tu punto inicial w1 w2 w3 (ej. 1 1 1): ");
        if (scanf("%lf %lf %lf", &x0[0], &x0[1], &x0[2]) != 3) { x0[0] = x0[1] = x0[2] = 1.0; }
        printf("Introduce el numero de escenarios por juego K (1000 = experimento completo): ");
        if (scanf("%d", &K_ESC) != 1) K_ESC = K_MAX;
    }
    if (K_ESC < 1 || K_ESC > K_MAX) K_ESC = K_MAX;
#ifdef _OPENMP
    printf("Hilos de OpenMP: %d\n", omp_get_max_threads());
#endif
    printf("Punto inicial: (%g, %g, %g); K = %d escenarios por juego\n\n", x0[0], x0[1], x0[2], K_ESC);

    // Paso 2
    // Reglas fijas en validación (semillas 10001 en adelante).
    double *fallas_regla[6], *tareas_regla[6], rohe_regla[6], fallas_media[6], tareas_media[6];
    for (int q = 0; q < 6; q++) {
        fallas_regla[q] = (double *)malloc(sizeof(double) * K_ESC);
        tareas_regla[q] = (double *)malloc(sizeof(double) * K_ESC);
        rohe_regla[q] = evaluar_juego(VAL_INI, K_ESC, reglas_id[q], iguales, NULL, fallas_regla[q], tareas_regla[q]);
        fallas_media[q] = 0; tareas_media[q] = 0;
        for (int k = 0; k < K_ESC; k++) { fallas_media[q] += fallas_regla[q][k] / K_ESC; tareas_media[q] += tareas_regla[q][k] / K_ESC; }
        printf("Validacion %-28s ROHE = %.6f  fallas = %.3f  tareas = %.1f\n", reglas_nom[q], rohe_regla[q], fallas_media[q], tareas_media[q]);
        fflush(stdout);
    }
    printf("\n");

    // Paso 3
    // Para cada juego de semillas, correr los 4 algoritmos.
    TRAZA = fopen("resultados/E2_convergencia.csv", "w");
    if (TRAZA) fprintf(TRAZA, "semillas,algoritmo,evaluacion,rohe\n");
    FILE *malla = fopen("resultados/E2_malla.csv", "w");
    if (malla) fprintf(malla, "semillas,w1,w2,w3,rohe\n");
    double *fallas_k = (double *)malloc(sizeof(double) * K_ESC), *tareas_k = (double *)malloc(sizeof(double) * K_ESC);
    for (int s = 0; s < 3; s++) {
        SEMILLA_INI = inicios[s];
        char etiqueta[20];
        sprintf(etiqueta, "%d-%d", inicios[s], inicios[s] + K_ESC - 1);
        double rohe_ig = evaluar_juego(SEMILLA_INI, K_ESC, REGLA_PESOS, iguales, NULL, NULL, NULL);
        printf("=== Semillas %s: ROHE con pesos iguales = %.6f ===\n", etiqueta, rohe_ig);

        for (int a = 0; a < 5; a++) {
            double x[NVAR], fx;
            memcpy(x, x0, sizeof(x));
            evaluaciones = 0;
            time_t t0 = time(NULL);
            printf("\n--- %s | semillas %s ---\n", nombres[a], etiqueta);
            strcpy(TRAZA_ALG, nombres[a]); strcpy(TRAZA_SEM, etiqueta);
            fflush(stdout);

            if (a == 0) fx = hooke_jeeves(x, 0.5, 2.0, 0.01);
            else if (a == 1) fx = nelder_mead(x, 0.5, 1.0, 2.0, 0.5, 0.5, 1e-6, 100);
            else if (a == 2) fx = powell(x, -1.0, 1.0, 5);
            else if (a == 3) fx = cauchy(x, 1e-4, 1e-8, 15, 1.0);
            else fx = cauchy(x, 0.25, 1e-8, 15, 1.0);

            Resultado *r = &R[nres++];
            strcpy(r->nombre, nombres[a]); strcpy(r->semillas, etiqueta);
            pesos_norm(x, r->w);
            r->rohe_ent = -fx;
            r->mejora_iguales = 100.0 * (r->rohe_ent / rohe_ig - 1.0);
            r->evals = evaluaciones;
            r->segundos = difftime(time(NULL), t0);

            // Paso 4: validación y fallas contra cada regla
            r->rohe_val = evaluar_juego(VAL_INI, K_ESC, REGLA_PESOS, r->w, NULL, fallas_k, tareas_k);
            r->fallas_val = 0; r->tareas_val = 0;
            for (int k = 0; k < K_ESC; k++) { r->fallas_val += fallas_k[k] / K_ESC; r->tareas_val += tareas_k[k] / K_ESC; }
            for (int q = 0; q < 6; q++)
                r->menos_fallas[q] = (fallas_media[q] > 0) ? 100.0 * (fallas_media[q] - r->fallas_val) / fallas_media[q] : 0.0;
            r->p_wilcoxon_cur = wilcoxon_p(fallas_k, fallas_regla[0], K_ESC);

            printf("El optimo es: w~ = (%.4f, %.4f, %.4f)\n", r->w[0], r->w[1], r->w[2]);
            printf("ROHE: %.6f | fallas en validacion: %.3f (%.1f%% menos que C.U.R.)\n", r->rohe_ent, r->fallas_val, r->menos_fallas[0]);
            printf("Evaluaciones: %ld | tiempo: %.0f s\n", r->evals, r->segundos);
            fflush(stdout);
        }
        // Malla del símplex (paso 0.05) con K_MALLA escenarios, solo para la gráfica
        if (malla) {
            int km = K_ESC < K_MALLA ? K_ESC : K_MALLA;
            printf("Calculando la malla del simplex (231 puntos, %d escenarios)...\n", km);
            fflush(stdout);
            for (int i = 0; i <= 20; i++) for (int j = 0; i + j <= 20; j++) {
                double wm[NVAR] = { i * 0.05, j * 0.05, 1.0 - (i + j) * 0.05 };
                if (wm[2] < 0) wm[2] = 0;
                fprintf(malla, "%s,%.2f,%.2f,%.2f,%.8f\n", etiqueta, wm[0], wm[1], wm[2],
                        evaluar_juego(SEMILLA_INI, km, REGLA_PESOS, wm, NULL, NULL, NULL));
            }
            fflush(malla);
        }
        printf("\n");
    }
    if (TRAZA) fclose(TRAZA);
    if (malla) fclose(malla);

    // Paso 5
    // Tablas del Experimento 2.
    FILE *out = fopen("resultados/E2_tabla_algoritmos.csv", "w");
    if (out) {
        fprintf(out, "semillas,algoritmo,w1_u,w2_r,w3_v,rohe_ent,mejora_ent_vs_iguales_pct,rohe_val,fallas_val,tareas_val");
        for (int q = 0; q < 6; q++) fprintf(out, ",pct_menos_fallas_vs_%s", reglas_nom[q]);
        fprintf(out, ",p_wilcoxon_vs_CUR,evaluaciones,segundos\n");
    }
    printf("\n=====================================================================================================================\n");
    printf("TABLA DEL EXPERIMENTO 2 (Fleet-DAgger; inicio (%g, %g, %g); K = %d; validacion: semillas %d-%d)\n",
           x0[0], x0[1], x0[2], K_ESC, VAL_INI, VAL_INI + K_ESC - 1);
    printf("=====================================================================================================================\n");
    printf("%-10s %-24s %7s %7s %7s %10s %8s %9s %9s %9s %10s %6s %7s\n", "Semillas", "Algoritmo", "w1(u)", "w2(r)", "w3(v)",
           "ROHE val", "Fallas", "-%CUR", "-%U.C.", "-%FIFO", "p(CUR)", "Evals", "Tiempo");
    printf("---------------------------------------------------------------------------------------------------------------------\n");
    for (int i = 0; i < nres; i++) {
        Resultado *r = &R[i];
        printf("%-10s %-24s %7.4f %7.4f %7.4f %10.5f %8.3f %8.1f%% %8.1f%% %8.1f%% %10.2e %6ld %6.0fs\n",
               r->semillas, r->nombre, r->w[0], r->w[1], r->w[2], r->rohe_val, r->fallas_val,
               r->menos_fallas[0], r->menos_fallas[1], r->menos_fallas[4], r->p_wilcoxon_cur, r->evals, r->segundos);
        if (out) {
            fprintf(out, "%s,%s,%.4f,%.4f,%.4f,%.6f,%.4f,%.6f,%.4f,%.2f", r->semillas, r->nombre, r->w[0], r->w[1], r->w[2],
                    r->rohe_ent, r->mejora_iguales, r->rohe_val, r->fallas_val, r->tareas_val);
            for (int q = 0; q < 6; q++) fprintf(out, ",%.3f", r->menos_fallas[q]);
            fprintf(out, ",%.3e,%ld,%.0f\n", r->p_wilcoxon_cur, r->evals, r->segundos);
        }
    }
    if (out) fclose(out);
    printf("---------------------------------------------------------------------------------------------------------------------\n");
    printf("(-%%CUR = porcentaje de fallas menos que C.U.R.; p(CUR) = prueba de Wilcoxon pareada por escenario)\n\n");

    FILE *out2 = fopen("resultados/E2_tabla_reglas.csv", "w");
    if (out2) fprintf(out2, "regla,rohe_val,fallas_val,tareas_val\n");
    printf("Reglas fijas en validacion:\n");
    for (int q = 0; q < 6; q++) {
        printf("  %-28s ROHE = %.6f  fallas = %8.3f  tareas = %.1f\n", reglas_nom[q], rohe_regla[q], fallas_media[q], tareas_media[q]);
        if (out2) fprintf(out2, "%s,%.6f,%.4f,%.2f\n", reglas_nom[q], rohe_regla[q], fallas_media[q], tareas_media[q]);
    }
    if (out2) fclose(out2);
    printf("\nTablas guardadas en resultados/E2_tabla_algoritmos.csv y resultados/E2_tabla_reglas.csv\n");

    for (int q = 0; q < 6; q++) { free(fallas_regla[q]); free(tareas_regla[q]); }
    free(fallas_k); free(tareas_k);
    if (interactivo) {
        printf("\nPresiona Enter para salir...");
        getchar(); getchar();
    }
    return 0;
}
