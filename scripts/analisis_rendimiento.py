import os
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd


def cargar_env(ruta_env: str = ".env") -> dict[str, str]:
    env_vars: dict[str, str] = {}
    p = Path(ruta_env)
    if not p.exists():
        return env_vars
    for linea in p.read_text(encoding="utf-8", errors="ignore").splitlines():
        linea = linea.strip()
        if not linea or linea.startswith("#") or "=" not in linea:
            continue
        k, v = linea.split("=", 1)
        env_vars[k.strip()] = v.strip()
    return env_vars


def obtener_config(nombre: str, env_file: dict[str, str], defecto: str = "") -> str:
    return os.environ.get(nombre) or env_file.get(nombre) or defecto


def main() -> int:
    env_file = cargar_env()
    ruta_log = Path(obtener_config("PATH_LOG_RENDIMIENTO", env_file, "logs/rendimiento_indice.csv"))
    dir_graficos = Path(obtener_config("PATH_GRAFICOS_RENDIMIENTO", env_file, "resultados/rendimiento_indice"))

    if not ruta_log.exists() or ruta_log.stat().st_size == 0:
        print(f"[ERROR] No existe o esta vacio el log de rendimiento: {ruta_log}")
        return 1

    df = pd.read_csv(ruta_log, sep=";")
    columnas_req = {"id", "inicio", "termino", "threads", "libros", "tiempo_s"}
    if not columnas_req.issubset(df.columns):
        print(f"[ERROR] Columnas faltantes en {ruta_log}. Esperadas: {sorted(columnas_req)}")
        return 1

    if df.empty:
        print(f"[ERROR] No hay registros en {ruta_log}")
        return 1

    df = df.sort_values("threads").reset_index(drop=True)
    threads = df["threads"].astype(int).tolist()
    tiempos = df["tiempo_s"].astype(float).tolist()
    libros = int(df["libros"].iloc[0])

    # Indicadores complementarios: productividad (libros/s) y speedup (T1 / Tp)
    t1_rows = df[df["threads"] == 1]["tiempo_s"]
    t1 = float(t1_rows.iloc[0]) if not t1_rows.empty else float(tiempos[0])
    df["productividad"] = df["libros"] / df["tiempo_s"].clip(lower=1e-6)
    df["speedup"] = t1 / df["tiempo_s"].clip(lower=1e-6)

    dir_graficos.mkdir(parents=True, exist_ok=True)

    # 1. Grafico obligatorio: Tiempo total vs Threads
    png_tiempo = dir_graficos / "01_tiempo_vs_threads.png"
    fig, ax = plt.subplots(figsize=(8.5, 5), dpi=130)
    ax.plot(threads, tiempos, marker="o", linewidth=2.2, color="#1f77b4")
    ax.set_title(f"Tiempo de procesamiento · {libros} libros", fontsize=13, pad=12)
    ax.set_xlabel("Threads")
    ax.set_ylabel("Tiempo (s)")
    ax.set_xticks(threads)
    ax.grid(True, linestyle="--", alpha=0.4)
    for t, val in zip(threads, tiempos):
        ax.annotate(f"{val:.2f} s", xy=(t, val), xytext=(0, 7),
                    textcoords="offset points", ha="center", fontsize=8.5)
    plt.tight_layout()
    plt.savefig(png_tiempo)
    plt.close(fig)

    # 2. Indicador complementario: Productividad (libros/s)
    png_prod = dir_graficos / "02_productividad.png"
    fig, ax = plt.subplots(figsize=(8.5, 5), dpi=130)
    x_pos = range(len(threads))
    barras = ax.bar(x_pos, df["productividad"], width=0.55, color="#2b6cb0")
    ax.set_title(f"Productividad del procesamiento paralelo ({libros} libros)", fontsize=13, pad=12)
    ax.set_xlabel("Threads")
    ax.set_ylabel("Productividad (libros/s)")
    ax.set_xticks(list(x_pos))
    ax.set_xticklabels([str(t) for t in threads])
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    for b in barras:
        h = b.get_height()
        ax.annotate(f"{h:.2f}", xy=(b.get_x() + b.get_width() / 2, h),
                    xytext=(0, 4), textcoords="offset points", ha="center", fontsize=8.5)
    plt.tight_layout()
    plt.savefig(png_prod)
    plt.close(fig)

    # 3. Indicador complementario: Factor de aceleracion (Speedup)
    png_speedup = dir_graficos / "03_speedup.png"
    fig, ax = plt.subplots(figsize=(8.5, 5), dpi=130)
    ax.plot(threads, threads, linestyle="--", color="#3182ce", label="Speedup Ideal")
    ax.plot(threads, df["speedup"], marker="o", linewidth=2.2, color="#dd6b20", label="Speedup Obtenido")
    ax.set_title("Factor de aceleración (Speedup)", fontsize=13, pad=12)
    ax.set_xlabel("Threads")
    ax.set_ylabel("Speedup (T1 / Tp)")
    ax.set_xticks(threads)
    ax.grid(True, linestyle="--", alpha=0.4)
    ax.legend()
    for t, sp in zip(threads, df["speedup"]):
        ax.annotate(f"{sp:.2f}x", xy=(t, sp), xytext=(0, 7),
                    textcoords="offset points", ha="center", fontsize=8.5)
    plt.tight_layout()
    plt.savefig(png_speedup)
    plt.close(fig)

    print("[PYTHON RENDIMIENTO] Indicadores calculados:")
    for _, row in df.iterrows():
        print(
            f"  Threads={int(row['threads']):2d} | Tiempo={row['tiempo_s']:.4f} s | "
            f"Productividad={row['productividad']:.2f} libros/s | Speedup={row['speedup']:.2f}x"
        )
    print(f"[PYTHON RENDIMIENTO] Graficos guardados en: {dir_graficos}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
