# SistOpe: Sistema Operativo, Concurrencia, IPC y Observabilidad (Entrega 4 · 2026)

**Asignatura:** INFO198 – Sistemas Operativos (Universidad Austral de Chile)  
**Versión:** Entrega 4 (Versión Final Integrada)

---

## 4.1. Descripción General del Sistema

`SistOpe` es un sistema modular en **C++17** y **Python 3** que integra en una sola aplicación todas las funcionalidades desarrolladas durante el semestre:

- **Entrega 1 y 2 (Administración y Utilidades Base):**
  - Autenticación por credenciales y control de acceso basado en perfiles (`USUARIOS.DAT` / `PERFILES.DAT` con respaldo en `.TXT`).
  - **Opción 1:** Administración de Usuarios y Perfiles (CRUD binario).
  - **Opción 2:** Multiplicador de Matrices $N \times M$ en subproceso independiente (`multiplicador`).
  - **Opción 4:** Validador de palíndromos.
  - **Opción 5:** Evaluación matemática $f(x) = x^2 + 2x + 8$.
  - **Opciones 6 y 7:** Conteo de texto (vocales, consonantes, caracteres especiales y palabras) sobre archivo `-f` o ruta manual.
- **Entrega 3 (Concurrencia, Semáforos y Sockets TCP):**
  - **Opción 3:** Juego multiplayer en tiempo real mediante sockets TCP (`servidor_juego` + `cliente_juego`).
  - **Opción 8:** Generación paralela del índice invertido sobre `LIBROS/` utilizando `std::thread` y semáforos POSIX (`sem_t`).
- **Entrega 4 (Caché, IPC, Rendimiento y Observabilidad):**
  - **Opción 9 (`Buscador SistOpe`):** Buscador distribuido en 3 procesos independientes (`buscador`, `cache`, `motor_busqueda`) comunicados mediante sockets TCP locales, con memoria caché acotada (`CACHE_SIZE`, política `LRU`/`FIFO`), cálculo de `score`, ranking `TOPK`, respuestas JSON, registro JSONL y gráfico comparativo automático en Python.
  - **Opción 10 (`Análisis de rendimiento del índice invertido`):** Coordinador externo (`coordinador_rendimiento`) que ejecuta secuencialmente `generador_indice` para `{1, 2, 4, 8, 16}` threads, mide tiempos con reloj monotónico (`std::chrono::steady_clock`), guarda `logs/rendimiento_indice.csv` e invoca automáticamente Python para generar gráficos de tiempo, productividad y speedup.
  - **Opción 11 (`Estadísticas del juego multiplayer`):** Procesamiento automático de `juego.log` (con `id_partida`) desde Python generando 5 gráficos PNG representativos en una sola ejecución.

---

## 4.2. Arquitectura del Sistema

```text
+-----------------------------------------------------------------------+
|                       SISTEMA PRINCIPAL C++                           |
|                       (SistOpe / src/main.cpp)                        |
+---+--------------------+--------------------+--------------------+----+
    | Opción 1-8         | Opción 9           | Opción 10          | Opción 11
    | (Heredadas)        v                    v                    v
    |         +--------------------+  +------------------+  +-------------------+
    |         | BUSCADOR (Proc. 1) |  | COORDINADOR      |  | ESTADISTICAS      |
    |         | buscador.cpp       |  | RENDIMIENTO      |  | PYTHON            |
    |         +---------+----------+  +--------+---------+  | estadisticas_     |
    |                   | TCP (CACHE_PORT)     | N_THREADS  | juego.py          |
    |                   v                      v {1..16}    +---------+---------+
    |         +--------------------+  +------------------+            ^
    |         | CACHE (Proc. 2)    |  | GENERADOR INDICE |            |
    |         | LRU/FIFO           |  | generador_indice |            |
    |         +---------+----------+  +--------+---------+            |
    |                   | TCP (MOTOR_PORT)     |                      |
    |                   v (solo en MISS)       v                      |
    |         +--------------------+  logs/rendimiento_indice.csv     |
    |         | MOTOR (Proc. 3)    |           |                      |
    |         | TOPK + Score       |           v                      |
    |         +---+------------+---+  analisis_rendimiento.py         |
    |             ^            ^               |                      |
    |             |            |               v                      |
    |  indice_invertido.idx  mapa_libros.txt  resultados/             |
    |                                         rendimiento_indice/*.png|
    |         logs/buscador.jsonl                                     |
    |             |                                                   |
    |             v                                                   |
    |     analisis_buscador.py ---> resultados/buscador/*.png         |
    |                                                                 |
    +---> Opción 3: servidor_juego <=== TCP ===> cliente_juego        |
                    |                                                 |
                    +--------------> juego.log (con id_partida) ------+
                                                                      |
                                                                      v
                                              resultados/estadisticas_juego/*.png
```

---

## 4.3. Buscador SistOpe (IPC, Caché, Reemplazo, Score, TOPK y JSON)

### Comunicación entre Procesos (IPC)
Se implementó **IPC mediante sockets TCP locales (`127.0.0.1`)** en puertos configurables (`CACHE_PORT=9001`, `MOTOR_PORT=9002`) sobre protocolo de línea (`PING`, `QUERY|<consulta>`, `SHUTDOWN`).
- Al iniciar `buscador`, valida `PATH_INDICE_INVERTIDO` y `PATH_MAPA_LIBROS`, muestra su `PID` y levanta en segundo plano a `motor_busqueda` y `cache` si no están activos, verificando su disponibilidad vía `PING`/`PONG|<pid>`.
- Al escribir `salir` o finalizar la entrada, `buscador` envía `SHUTDOWN` a `cache`, quien lo propaga a `motor_busqueda`, esperando la finalización ordenada de ambos procesos hijos y cerrando todos los sockets y descriptores sin dejar procesos huérfanos.

### Memoria Caché y Política de Reemplazo
El proceso `cache` mantiene como máximo `CACHE_SIZE` entradas distintas en memoria usando una estructura $O(1)$ compuesta por `std::list` + `std::unordered_map` (`CACHE_POLICY`, configurable entre **`LRU`** por defecto y **`FIFO`**):
- **CACHE HIT:** Si la consulta normalizada está presente en caché, en modo `LRU` se promueve el nodo al frente de la lista, se mide únicamente el tiempo de acceso local (`tiempo_cache_ms`), se fija `tiempo_motor_ms = 0` sin contactar al motor y se retorna `"origen_respuesta": "CACHE"` con un nuevo `tiempo_total_ms`.
- **CACHE MISS:** Si no está en caché, consulta a `motor_busqueda` por TCP, almacena el resultado aplicando reemplazo (desalojando el nodo menos usado recientemente en `LRU` o el más antiguo en `FIFO` cuando `size == CACHE_SIZE`) y retorna `"origen_respuesta": "MOTOR_BUSQUEDA"`. En este caso, `tiempo_cache_ms` mide únicamente la búsqueda y posterior inserción local, excluyendo el tiempo de espera del motor.

### Cálculo de Score, TOPK y Respuesta JSON
- **Normalización:** Se comparte la función `normalizarTokensUTF8` entre el indexador, la caché y el motor (minúsculas ASCII y vocales/eñes UTF-8 Latin).
- **Score:** Para los términos únicos de la consulta presentes en `indice_invertido.idx`, el motor suma sus frecuencias de aparición por libro: $\text{Score}(L) = \sum_{t \in Q} \text{freq}(t, L)$.
- **TOPK:** Se ordenan los libros descendentemente por `score` (desempate por `id_libro` ascendente), se conservan como máximo `TOPK` elementos y se traduce cada ID mediante `mapa_libros.txt`. Las consultas sin coincidencias devuelven `"respuesta": []` de manera controlada.
- **Registro y Gráfico:** `buscador` persiste cada consulta en `PATH_LOG_BUSCADOR` (`logs/buscador.jsonl`) y, al cerrar, invoca automáticamente `scripts/analisis_buscador.py` para generar `resultados/buscador/rendimiento_cache.png`.

---

## 4.4. Rendimiento del Procesamiento Paralelo

La **Opción 10** invoca al coordinador externo `coordinador_rendimiento`:
1. Configura `int CANT_THREADS[] = {1, 2, 4, 8, 16};`.
2. Recorre el arreglo secuencialmente, asigna `N_THREADS` en el entorno del proceso hijo y ejecuta `generador_indice` esperando su término antes de iniciar la siguiente corrida, garantizando el mismo conjunto de **80 libros**, algoritmo y configuración general.
3. Mide el tiempo transcurrido $T = t_{\text{fin}} - t_{\text{inicio}}$ con `std::chrono::steady_clock` (reloj monotónico) y registra cada corrida en `logs/rendimiento_indice.csv` (`id;inicio;termino;threads;libros;tiempo_s`).
4. Invoca automáticamente `scripts/analisis_rendimiento.py`, que calcula:
   - **Productividad:** $\text{Productividad} = \frac{\text{libros}}{\text{tiempo}}$ (libros/s).
   - **Speedup:** $S_p = \frac{T_1}{T_p}$.
   - Y genera 3 gráficos PNG en `resultados/rendimiento_indice/`:
     - `01_tiempo_vs_threads.png` *(obligatorio)*
     - `02_productividad.png` *(complementario)*
     - `03_speedup.png` *(complementario)*

---

## 4.5. Estadísticas del Juego Multiplayer

El servidor `servidor_juego` registra cada evento con identificador de partida autoincremental persistente en el formato de 6 columnas:
```text
id_partida;fecha_hora;jugador;equipo;accion;valor
```
La **Opción 11** ejecuta automáticamente `scripts/estadisticas_juego.py`, el cual valida el archivo, agrupa los eventos por `id_partida` y genera en una sola ejecución los **5 gráficos PNG** en `resultados/estadisticas_juego/`:

| # | Nombre | Objetivo | Datos utilizados | Cálculo | Gráfico | Interpretación (datos reales) |
|---|---|---|---|---|---|---|
| 1 | `01_jugadores_por_equipo` | Medir la participación y balance de equipos en cada partida | `id_partida`, `jugador`, `equipo` | Conteo de jugadores únicos por equipo en cada `id_partida` | Barras agrupadas | En las 12 partidas jugadas participaron entre 2 y 6 jugadores por equipo, manteniendo equipos competitivos en todas ellas. |
| 2 | `02_partidas_ganadas` | Evaluar la tasa de éxito histórica de cada equipo | `id_partida`, `accion=FIN_PARTIDA`, `valor=Ganador=...` | Conteo de victorias y porcentaje sobre el total de partidas finalizadas | Torta | Sobre 12 partidas finalizadas, `EquipoA` obtuvo 8 victorias (**66.7%**) y `EquipoB` obtuvo 4 victorias (**33.3%**). |
| 3 | `03_duracion_partidas` | Analizar la duración temporal de las partidas completas | `id_partida`, timestamps de `INICIO_PARTIDA` y `FIN_PARTIDA` | $\Delta t = t_{\text{fin}} - t_{\text{inicio}}$ en segundos y promedio global | Líneas + promedio | Las 12 partidas duraron entre **19 s** (P10) y **35 s** (P3), con un promedio real de **27.3 s**. |
| 4 | `04_resultados_dado` | Verificar la distribución empírica de los lanzamientos del dado | `accion=LANZA_DADO`, `valor` (1 a `DADO_R`) | Frecuencia absoluta por cada cara del dado | Barras | En 320 lanzamientos totales, todas las caras (1–6) tuvieron alta presencia (entre 41 y 70 apariciones), reflejando aleatoriedad uniforme (`std::mt19937`). |
| 5 | `05_tiempo_respuesta` | Medir la latencia de decisión de cada jugador en su turno | `id_partida`, `jugador`, timestamps de `CAMBIO_TURNO` y `LANZA_DADO` | $\Delta t_{\text{resp}} = t_{\text{lanza\_dado}} - t_{\text{cambio\_turno}}$ por jugador | Violín | Se observa claramente la diferencia entre jugadores rápidos (ej. `Juan`, mediana ~0.5 s) y jugadores más pausados (ej. `Ana`, mediana ~1.5 s). |

---

## 4.6. Variables de Entorno (`.env`)

### Variables Obligatorias
| Variable | Descripción | Ejemplo / Valor |
|---|---|---|
| `N_THREADS` | Cantidad de threads trabajadores para el índice invertido | `4` |
| `CACHE_SIZE` | Cantidad máxima de consultas distintas en memoria caché | `5` |
| `TOPK` | Máximo de libros devueltos por el motor de búsqueda | `5` |

### Variables Complementarias y Heredadas
| Variable | Descripción | Valor por defecto |
|---|---|---|
| `CACHE_POLICY` | Política de reemplazo de caché (`LRU` o `FIFO`) | `LRU` |
| `BUSCADOR_HOST` | Host IPC para los procesos del buscador | `127.0.0.1` |
| `CACHE_PORT` | Puerto TCP del proceso `cache` | `9001` |
| `MOTOR_PORT` | Puerto TCP del proceso `motor_busqueda` | `9002` |
| `PYTHON_CMD` | Comando invocador de Python (`py` en Windows / `python3` en Linux) | `py` |
| `PATH_BUSCADOR` | Ruta del programa `buscador` | `buscador.exe` |
| `PATH_CACHE` | Ruta del programa `cache` | `cache.exe` |
| `PATH_MOTOR_BUSQUEDA` | Ruta del programa `motor_busqueda` | `motor_busqueda.exe` |
| `PATH_GENERADOR_INDICE` | Ruta del generador independiente de índice | `generador_indice.exe` |
| `PATH_INDICE_INVERTIDO` | Archivo del índice invertido (`INDICE_FILE` como fallback) | `indice_invertido.idx` |
| `PATH_MAPA_LIBROS` | Archivo de mapeo `id;libro` (`MAPA_LIBROS_FILE` como fallback) | `mapa_libros.txt` |
| `PATH_LOG_BUSCADOR` | Log JSONL de consultas del buscador | `logs/buscador.jsonl` |
| `PATH_ANALISIS_BUSCADOR` | Script Python comparativo de caché | `scripts/analisis_buscador.py` |
| `PATH_GRAFICOS_BUSCADOR` | Carpeta de gráficos PNG del buscador | `resultados/buscador` |
| `PATH_ANALISIS_RENDIMIENTO` | Ruta del coordinador de rendimiento paralelo | `coordinador_rendimiento.exe` |
| `PATH_LOG_RENDIMIENTO` | Log CSV de ejecuciones paralelas | `logs/rendimiento_indice.csv` |
| `PATH_PYTHON_RENDIMIENTO` | Script Python de rendimiento del índice | `scripts/analisis_rendimiento.py` |
| `PATH_GRAFICOS_RENDIMIENTO` | Carpeta de gráficos PNG de rendimiento | `resultados/rendimiento_indice` |
| `PATH_LOG_JUEGO` | Log del juego multiplayer (`GAME_LOG` como fallback) | `juego.log` |
| `PATH_PYTHON_ESTADISTICAS` | Script Python de estadísticas del juego | `scripts/estadisticas_juego.py` |
| `PATH_GRAFICOS_JUEGO` | Carpeta de gráficos PNG del juego | `resultados/estadisticas_juego` |
| `USER_FILE`, `PERFIL_FILE`, `MULTIPLICADOR_EXE`, `LIBROS_DIR`, `GAME_HOST`, `GAME_PORT`, `TABLERO_X`, `DADO_R` | Variables heredadas de Entregas 1–3 | Ver `.env` |

---

## 4.7. Requisitos e Instalación

- **Compilador C++:** `g++` con soporte C++17 y `pthread` (probado en Windows con MinGW-w64 `g++ 16.2.0` + `GNU Make 4.4.1`, y compatible con Linux/WSL).
- **Python:** Python 3.10+ (probado con **Python 3.15.1**).
- **Dependencias Python (`requirements.txt`):**
  ```text
  matplotlib>=3.8.0
  pandas>=2.2.0
  numpy>=1.26.0
  ```

Instalación de dependencias Python:
```bash
py -m pip install -r requirements.txt
# En Linux/WSL:
# python3 -m pip install -r requirements.txt
```

---

## 4.8. Compilación y Ejecución

### Compilación
En Windows (MinGW):
```bash
mingw32-make clean
mingw32-make all
```
En Linux / WSL:
```bash
make clean
make all
```
*(En Linux/WSL, ajuste `PYTHON_CMD=python3` y los nombres sin `.exe` en `.env` si se desea; el código resuelve `.exe` automáticamente en sistemas POSIX.)*

Esto genera los 9 ejecutables del sistema:
`SistOpe.exe`, `multiplicador.exe`, `servidor_juego.exe`, `cliente_juego.exe`, `motor_busqueda.exe`, `cache.exe`, `buscador.exe`, `generador_indice.exe`, `coordinador_rendimiento.exe`.

### Ejecución del Sistema Principal
```bash
./SistOpe.exe -u PorDefecto -p 123 -f A.TXT
```
Desde el menú principal:
- **Opción 8:** Genera `indice_invertido.idx` y `mapa_libros.txt`.
- **Opción 9:** Ejecuta `Buscador SistOpe` (valida índice y mapa antes de iniciar).
- **Opción 10:** Ejecuta `Análisis de rendimiento del índice invertido` (corre `{1,2,4,8,16}` threads y genera los 3 gráficos).
- **Opción 11:** Ejecuta `Estadísticas del juego multiplayer` (procesa `juego.log` y genera los 5 gráficos).

---

## 4.9. Evidencias de Ejecuciones Reales

### A. Ejemplos Reales de Respuesta JSON del Buscador

**Consulta con CACHE MISS (`origen_respuesta: "MOTOR_BUSQUEDA"`):**
```json
{
  "query": "anillo rojo",
  "origen_respuesta": "MOTOR_BUSQUEDA",
  "tiempo_cache_ms": 0.072,
  "tiempo_motor_ms": 0.174,
  "tiempo_total_ms": 8.255,
  "topk": 5,
  "respuesta": [
    {
      "libro": "naturaleza_Cuentos_de_la_Selva.txt",
      "score": 300
    },
    {
      "libro": "ciencia_ficcion_De_la_Tierra_a_la_Luna.txt",
      "score": 70
    },
    {
      "libro": "BIBLIA COMPLETA.txt",
      "score": 53
    },
    {
      "libro": "Anna Karenina.txt",
      "score": 42
    },
    {
      "libro": "El mercader de Venecia.txt",
      "score": 40
    }
  ]
}
```

**Consulta repetida con CACHE HIT (`origen_respuesta: "CACHE"`, `tiempo_motor_ms: 0`):**
```json
{
  "query": "anillo rojo",
  "origen_respuesta": "CACHE",
  "tiempo_cache_ms": 0.026,
  "tiempo_motor_ms": 0,
  "tiempo_total_ms": 1.186,
  "topk": 5,
  "respuesta": [
    {
      "libro": "naturaleza_Cuentos_de_la_Selva.txt",
      "score": 300
    },
    {
      "libro": "ciencia_ficcion_De_la_Tierra_a_la_Luna.txt",
      "score": 70
    },
    {
      "libro": "BIBLIA COMPLETA.txt",
      "score": 53
    },
    {
      "libro": "Anna Karenina.txt",
      "score": 42
    },
    {
      "libro": "El mercader de Venecia.txt",
      "score": 40
    }
  ]
}
```

**Consulta sin resultados (`"respuesta": []`):**
```json
{
  "query": "xyz123",
  "origen_respuesta": "MOTOR_BUSQUEDA",
  "tiempo_cache_ms": 0.021,
  "tiempo_motor_ms": 0.024,
  "tiempo_total_ms": 1.765,
  "topk": 5,
  "respuesta": []
}
```

### B. Extractos de Logs Reales

**Log del Buscador (`logs/buscador.jsonl`):**
```json
{"timestamp":"2026-12-10 16:49:45","pid":21044,"query":"anillo rojo","origen_respuesta":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.072,"tiempo_motor_ms":0.174,"tiempo_total_ms":8.255,"topk":5,"cantidad_resultados":5}
{"timestamp":"2026-12-10 16:49:45","pid":21044,"query":"anillo rojo","origen_respuesta":"CACHE","tiempo_cache_ms":0.026,"tiempo_motor_ms":0,"tiempo_total_ms":1.186,"topk":5,"cantidad_resultados":5}
{"timestamp":"2026-12-10 16:49:45","pid":21044,"query":"principito rosa","origen_respuesta":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.023,"tiempo_motor_ms":0.1,"tiempo_total_ms":3.372,"topk":5,"cantidad_resultados":5}
{"timestamp":"2026-12-10 16:49:45","pid":21044,"query":"alicia mar","origen_respuesta":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.028,"tiempo_motor_ms":0.111,"tiempo_total_ms":3.211,"topk":5,"cantidad_resultados":5}
{"timestamp":"2026-12-10 16:49:45","pid":21044,"query":"xyz123","origen_respuesta":"MOTOR_BUSQUEDA","tiempo_cache_ms":0.021,"tiempo_motor_ms":0.024,"tiempo_total_ms":1.765,"topk":5,"cantidad_resultados":0}
```

**Log de Rendimiento del Índice (`logs/rendimiento_indice.csv`):**
```csv
id;inicio;termino;threads;libros;tiempo_s
1;2026-12-10 16:50:08;2026-12-10 16:50:41;1;80;32.7525
2;2026-12-10 16:50:41;2026-12-10 16:50:57;2;80;16.8368
3;2026-12-10 16:50:57;2026-12-10 16:51:10;4;80;13.0400
4;2026-12-10 16:51:10;2026-12-10 16:51:23;8;80;12.7952
5;2026-12-10 16:51:23;2026-12-10 16:51:36;16;80;12.2588
```

**Log del Juego Multiplayer (`juego.log`, 12 partidas reales finalizadas / 1251 eventos):**
```text
1;2026-12-10 16:57:34;Ana;EquipoB;CONECTA;-
1;2026-12-10 16:57:34;Ana;EquipoB;ASIGNA_EQUIPO;EquipoB
1;2026-12-10 16:57:34;SISTEMA;TODOS;INICIO_PARTIDA;Tablero=50,Dado=6
1;2026-12-10 16:57:34;Pedro;EquipoA;CAMBIO_TURNO;-
1;2026-12-10 16:57:35;Pedro;EquipoA;LANZA_DADO;3
1;2026-12-10 16:57:35;Pedro;EquipoA;AVANZA;0->3
...
1;2026-12-10 16:58:05;SISTEMA;TODOS;FIN_PARTIDA;Ganador=EquipoB
```

### C. Gráficos Generados (Ejecuciones Reales)

#### Problema 1 – Rendimiento de Memoria Caché
![Rendimiento del buscador](resultados/buscador/rendimiento_cache.png)

#### Problema 2A – Rendimiento del Procesamiento Paralelo
![Tiempo vs Threads](resultados/rendimiento_indice/01_tiempo_vs_threads.png)
![Productividad](resultados/rendimiento_indice/02_productividad.png)
![Speedup](resultados/rendimiento_indice/03_speedup.png)

#### Problema 2B – Estadísticas del Juego Multiplayer
![Jugadores por equipo](resultados/estadisticas_juego/01_jugadores_por_equipo.png)
![Partidas ganadas](resultados/estadisticas_juego/02_partidas_ganadas.png)
![Duración de partidas](resultados/estadisticas_juego/03_duracion_partidas.png)
![Resultados del dado](resultados/estadisticas_juego/04_resultados_dado.png)
![Tiempo de respuesta](resultados/estadisticas_juego/05_tiempo_respuesta.png)
