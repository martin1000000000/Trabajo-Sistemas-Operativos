import json
import os
import sys
from pathlib import Path

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np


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
    ruta_log = Path(obtener_config("PATH_LOG_BUSCADOR", env_file, "logs/buscador.jsonl"))
    dir_graficos = Path(obtener_config("PATH_GRAFICOS_BUSCADOR", env_file, "resultados/buscador"))

    if not ruta_log.exists() or ruta_log.stat().st_size == 0:
        print(f"[ERROR] No existe o esta vacio el log de consultas: {ruta_log}")
        return 1

    registros = []
    with ruta_log.open("r", encoding="utf-8", errors="replace") as f:
        for num_linea, linea in enumerate(f, start=1):
            linea = linea.strip()
            if not linea:
                continue
            try:
                registros.append(json.loads(linea))
            except json.JSONDecodeError:
                print(f"[AVISO] Linea JSONL invalida #{num_linea} ignorada.")

    if not registros:
        print(f"[ERROR] No se encontraron registros validos en {ruta_log}")
        return 1

    # Agrupar tiempos por consulta normalizada
    por_consulta: dict[str, dict[str, list[float]]] = {}
    orden_consultas: list[str] = []
    for reg in registros:
        q = " ".join(str(reg.get("query", "")).strip().lower().split())
        if not q:
            continue
        origen = str(reg.get("origen_respuesta", "")).upper()
        t_total = float(reg.get("tiempo_total_ms", 0.0))
        if q not in por_consulta:
            por_consulta[q] = {"MOTOR_BUSQUEDA": [], "CACHE": []}
            orden_consultas.append(q)
        if origen in por_consulta[q]:
            por_consulta[q][origen].append(t_total)

    # Seleccionar consultas que tienen ambos origenes (Motor y Cache) para comparacion directa
    pares = [
        (
            q,
            float(np.mean(por_consulta[q]["MOTOR_BUSQUEDA"])),
            float(np.mean(por_consulta[q]["CACHE"])),
        )
        for q in orden_consultas
        if por_consulta[q]["MOTOR_BUSQUEDA"] and por_consulta[q]["CACHE"]
    ]

    if not pares:
        print("[AVISO] No hay consultas repetidas con registros tanto de MOTOR_BUSQUEDA como de CACHE.")
        return 0

    dir_graficos.mkdir(parents=True, exist_ok=True)
    ruta_png = dir_graficos / "rendimiento_cache.png"

    etiquetas = [p[0] if len(p[0]) <= 18 else p[0][:15] + "..." for p in pares]
    tiempos_motor = [p[1] for p in pares]
    tiempos_cache = [p[2] for p in pares]

    x = np.arange(len(etiquetas))
    ancho = 0.36

    fig, ax = plt.subplots(figsize=(max(8, len(etiquetas) * 1.4), 5.2), dpi=130)
    barras_motor = ax.bar(x - ancho / 2, tiempos_motor, ancho, label="Motor (MISS)", color="#2b6cb0")
    barras_cache = ax.bar(x + ancho / 2, tiempos_cache, ancho, label="Caché (HIT)", color="#dd6b20")

    ax.set_title("Rendimiento del buscador: Motor de Búsqueda vs Memoria Caché", fontsize=13, pad=12)
    ax.set_ylabel("Tiempo total percibido (ms)")
    ax.set_xlabel("Consulta")
    ax.set_xticks(x)
    ax.set_xticklabels(etiquetas, rotation=15, ha="right")
    ax.grid(axis="y", linestyle="--", alpha=0.4)
    ax.legend()

    for b in barras_motor:
        h = b.get_height()
        ax.annotate(f"{h:.2f}", xy=(b.get_x() + b.get_width() / 2, h),
                    xytext=(0, 3), textcoords="offset points", ha="center", va="bottom", fontsize=8)
    for b in barras_cache:
        h = b.get_height()
        ax.annotate(f"{h:.2f}", xy=(b.get_x() + b.get_width() / 2, h),
                    xytext=(0, 3), textcoords="offset points", ha="center", va="bottom", fontsize=8)

    plt.tight_layout()
    plt.savefig(ruta_png)
    plt.close(fig)

    prom_motor = float(np.mean(tiempos_motor))
    prom_cache = float(np.mean(tiempos_cache))
    print(f"[ANALISIS BUSCADOR] Registros totales: {len(registros)} | Consultas comparadas: {len(pares)}")
    print(f"[ANALISIS BUSCADOR] Promedio Motor: {prom_motor:.3f} ms | Promedio Cache: {prom_cache:.3f} ms")
    print(f"[ANALISIS BUSCADOR] Grafico guardado en: {ruta_png}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
