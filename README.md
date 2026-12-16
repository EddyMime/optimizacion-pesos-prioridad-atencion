# Optimización de los pesos de una función de prioridad de atención humana mediante métodos clásicos

**Edwin Baruch Zamora Carmona**
Instituto de Investigaciones en Inteligencia Artificial, Universidad Veracruzana, Xalapa, Veracruz, México.

En este repositorio guardo los programas, los datos y los resultados de mi proyecto de optimización. El escenario es una flota de robots, reproducida con una simulación de eventos discretos en C, con pocos operadores humanos (por ejemplo, alguien con un visor de realidad virtual) que tienen que decidir a qué robot ayudar primero. Cada robot que pide ayuda recibe una prioridad

$$P_i = \tilde w_1 u_i + \tilde w_2 r_i + \tilde w_3 v_i ,$$

donde $u_i$ es la incertidumbre, $r_i$ el riesgo y $v_i$ la urgencia (cuánto lleva esperando). Los pesos se normalizan, $\tilde w_j = |w_j| / \sum |w|$, y lo que busco son los pesos que maximizan el ROHE (*Return on Human Effort*, Hoque et al., CoRL 2022):

$$\min_{\mathbf w} f(\mathbf w) = -\frac{1}{K}\sum_{k=1}^{K} \mathrm{ROHE}_k(\mathbf w), \qquad \mathrm{ROHE}_k = \frac{M}{N}\cdot\frac{S_k}{1 + H_k}.$$

La función objetivo es escalonada (constante a pedazos), así que el gradiente es cero casi en todas partes. Por eso comparo cuatro métodos clásicos, casi todos de búsqueda directa:

1. Hooke-Jeeves
2. Simplex de Nelder-Mead
3. Direcciones conjugadas de Powell con búsqueda lineal por sección dorada
4. Cauchy (descenso más pronunciado) con gradiente numérico, con $h = 10^{-4}$ y $h = 0.25$

Todos arrancan en $\mathbf w^{(0)} = (1, 1, 1)$.

## Experimentos

**Experimento 1.** Flota de $N = 10$ robots y $M = 1$ operador (la proporción 10:1 de Fleet-DAgger), $T = 1000$ pasos, $t_T = 10$, $t_R = 20$, $\theta = 0.85$. Uso tres juegos de 1000 escenarios para entrenar (semillas 1–1000, 1001–2000 y 2001–3000) y 1000 escenarios nuevos para validar (semillas 10001–11000).

**Experimento 2.** Los parámetros exactos de Fleet-DAgger: $N = 100$, $M = 10$, $T = 10 000$, $t_T = 5$, $t_R = 5$ y el tiempo humano en cientos de pasos. Comparo los pesos optimizados contra las reglas de Fleet-DAgger (C.U.R., Fleet-EnsembleDAgger U.C., Random, Constraint), contra FIFO (orden de llegada) y contra pesos iguales, y cuento cuántas fallas tienen de menos. La diferencia en fallas la pruebo con Wilcoxon pareado por escenario.

En los dos experimentos, cada tarea tiene $u, r \sim U(0,1)$, una duración de 20 a 60 pasos y una falla geométrica con probabilidad $0.02 r$ por paso de espera. La urgencia no es un dato: se calcula mientras el robot espera, como $v = \min(1, \text{espera}/40)$.

## Estructura

```
0_instalar_compilador.bat        instala GCC (WinLibs) con winget
1_correr_experimento1.bat        compila y corre el Experimento 1
2_prueba_experimento2.bat        prueba rápida del Experimento 2 (K = 10)
3_experimento2_completo.bat      Experimento 2 completo (K = 1000)
4_hacer_graficas.bat             dibuja las gráficas a partir de los CSV de resultados
5_tablas_articulo.bat            arma las tablas del artículo a partir de los CSV de resultados
Experimento 1/
  Experimento1_Pesos_Prioridad_Zamora.c
  datos/                         los 4 juegos de escenarios en CSV (600 000 filas cada uno)
  resultados/                    tablas, convergencia, malla del símplex y salida de la terminal
  graficas/                      gráficas en SVG y PNG
Experimento 2/
  Experimento2_Fleet_DAgger_Zamora.c
  resultados/                    tablas de algoritmos y de reglas, y salida de la terminal
  graficas/                      gráficas en SVG y PNG
Graficas/
  Graficas_Experimentos_Zamora.c lee los CSV de resultados y dibuja las gráficas en SVG
  convertir_png.ps1              convierte los SVG a PNG con Microsoft Edge
Tablas/
  Tablas_Articulo_Zamora.c       lee los CSV de resultados y calcula las tablas del artículo
  tablas_articulo.txt            tablas en texto (pesos, fallas, % contra C.U.R., ROHE, Wilcoxon)
  tablas_articulo.tex            las mismas filas listas para LaTeX
```

Los CSV de `datos/` tienen las columnas `semilla, robot, tarea, u, r, duracion, exito, paso_falla`. Estos CSV los generé con un script auxiliar hecho con ayuda de una herramienta de inteligencia artificial; no está en el repositorio, pero los archivos traen sus semillas y todos los resultados salen de correr los programas en C. En el Experimento 2 los escenarios no se guardan (pesarían varios GB): el programa genera cada uno a partir de su semilla.

En las tablas de salida del Experimento 2 la regla FIFO aparece con la etiqueta "FIFO (ThriftyDAgger)"; es la regla de orden de llegada, no ThriftyDAgger.

## Cómo correrlo

En Windows, doble clic en los `.bat` en orden. O, desde una terminal dentro de la carpeta de cada experimento:

```
gcc -std=c11 -O2 -o Experimento1.exe Experimento1_Pesos_Prioridad_Zamora.c -lm
.\Experimento1.exe 1 1 1

gcc -std=c11 -O2 -fopenmp -o Experimento2.exe Experimento2_Fleet_DAgger_Zamora.c -lm
.\Experimento2.exe 1 1 1 1000
```

Para las gráficas, dentro de `Graficas/`:

```
gcc -std=c11 -O2 -o Graficas.exe Graficas_Experimentos_Zamora.c -lm
.\Graficas.exe
```

Para las tablas del artículo, dentro de `Tablas/`:

```
gcc -std=c11 -O2 -o Tablas.exe Tablas_Articulo_Zamora.c -lm
.\Tablas.exe
```

Los argumentos son el punto inicial $(w_1, w_2, w_3)$ y, en el Experimento 2, el número de escenarios por juego $K$. Sin argumentos, el programa los pregunta.

## Resultados

**Experimento 1** (validación con 1000 escenarios nuevos). C.U.R. tiene 12.3 fallas por escenario; los pesos optimizados, unas 9.3, y un ROHE 4.5 % mayor.

| Algoritmo | $\tilde w_1$ (u) | $\tilde w_2$ (r) | $\tilde w_3$ (v) | Evaluaciones (media) |
|---|---|---|---|---|
| Hooke-Jeeves | 0.235 ± 0.094 | 0.765 ± 0.094 | 0.000 | 88 |
| Nelder-Mead | 0.215 ± 0.097 | 0.781 ± 0.095 | 0.003 | 63 |
| Powell + sección dorada | 0.021 ± 0.014 | 0.976 ± 0.015 | 0.003 | 186 |
| Cauchy, $h = 0.25$ | 0.274 ± 0.036 | 0.721 ± 0.040 | 0.004 | 77 |
| Cauchy, $h = 10^{-4}$ | casi no se mueve de $(⅓, ⅓, ⅓)$ | | | 33 |

(media ± desviación estándar en los tres juegos de semillas)

**Experimento 2** (parámetros de Fleet-DAgger, $K = 1000$). Con los pesos optimizados, las fallas bajan de 4.36 (C.U.R.) a entre 2.34 y 2.43 por escenario: alrededor de 45 % menos que C.U.R. y que U.C., y 35 % menos que FIFO, con $p < 10^{-90}$ (Wilcoxon). La única excepción es Cauchy con $h = 10^{-4}$ en la primera semilla, que se queda en 3.09 fallas (29 % menos que C.U.R.). El ROHE casi no cambia (alrededor de 0.01 % más que C.U.R.): en este experimento la función es prácticamente plana.

### Gráficas

Las dibuja `Graficas/Graficas_Experimentos_Zamora.c` a partir de los CSV de `resultados/`.

**Experimento 1: dónde encuentra cada algoritmo el óptimo.** El fondo es el ROHE promedio en una malla del símplex de pesos (paso 0.05, 231 puntos); la estrella es el punto inicial normalizado.

![E1 óptimos en el símplex](Experimento%201/graficas/E1_optimos_simplex.png)

**Experimento 1: convergencia** (mejor ROHE encontrado hasta cada evaluación de la función objetivo).

![E1 convergencia](Experimento%201/graficas/E1_convergencia.png)

**Experimento 1: fallas en validación.**

![E1 fallas](Experimento%201/graficas/E1_fallas.png)

**Experimento 2: dónde encuentra cada algoritmo el óptimo** (parámetros de Fleet-DAgger). Aquí el fondo está en % sobre el promedio de la malla (calculada con 50 escenarios por punto), porque el ROHE casi no cambia en todo el símplex.

![E2 óptimos en el símplex](Experimento%202/graficas/E2_optimos_simplex.png)

**Experimento 2: convergencia** (mejora del mejor ROHE sobre el punto inicial, en %).

![E2 convergencia](Experimento%202/graficas/E2_convergencia.png)

**Experimento 2: fallas en validación.**

![E2 fallas](Experimento%202/graficas/E2_fallas.png)

Lo que saco de los dos experimentos:

- El riesgo es el criterio que más pesa; la incertidumbre ayuda menos, al revés del orden que usa C.U.R.
- En el Experimento 1 la urgencia queda en cero. En el Experimento 2 aparece, pero solo porque la función es tan plana que cualquier punto de esa zona da casi lo mismo.
- El gradiente numérico con $h$ pequeño no sirve en una función escalonada; con $h = 0.25$ sí funciona.
- Hooke-Jeeves y Nelder-Mead son los más confiables. Nelder-Mead es el más barato y Powell el más caro en evaluaciones.

**Limitaciones.** El escenario y los datos son sintéticos; $\theta$, la espera máxima y la probabilidad de falla son supuestos míos. El simulador no aprende (la política de los robots es fija), y no uso los entornos de física de Fleet-DAgger, que necesitan Isaac Gym con GPU.

## Referencia

R. Hoque, L. Y. Chen, S. Sharma, K. Dharmarajan, B. Thananjeyan, P. Abbeel y K. Goldberg. *Fleet-DAgger: Interactive Robot Fleet Learning with Scalable Human Supervision*. Conference on Robot Learning (CoRL), 2022.
