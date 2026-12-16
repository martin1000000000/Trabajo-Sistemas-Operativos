import os
import sys
from collections import Counter, defaultdict
from datetime import datetime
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


def obtener_config(nombres: list[str], env_file: dict[str, str], defecto: str = "") -> str:
    for n in nombres:
        if os.environ.get(n):
            return os.environ[n]
    for n in nombres:
        if env_file.get(n):
            return env_file[n]
    return defecto


def parsear_log(ruta_log: Path):
    eventos = []
    lineas_invalidas = 0
    with ruta_log.open("r", encoding="utf-8", errors="replace") as f:
        for linea in f:
            linea = linea.strip()
            if not linea:
                continue
            partes = linea.split(";")
            if len(partes) < 5:
                lineas_invalidas += 1
                continue
            # Formato nuevo: id_partida;fecha_hora;jugador;equipo;accion;valor
            if partes[0].isdigit():
                id_partida = int(partes[0])
                fecha_str = partes[1]
                jugador = partes[2]
                equipo = partes[3]
                accion = partes[4]
                valor = ";".join(partes[5:]) if len(partes) > 5 else "-"
            else:
                # Fallback defensivo si hubiera alguna linea sin id_partida
                lineas_invalidas += 1
                continue

            try:
                ts = datetime.strptime(fecha_str, "%Y-%m-%d %H:%M:%S")
            except ValueError:
                lineas_invalidas += 1
                continue

            eventos.append({
                "id_partida": id_partida,
                "ts": ts,
                "jugador": jugador,
                "equipo": equipo,
                "accion": accion,
                "valor": valor,
            })
    return eventos, lineas_invalidas


def main() -> int:
    env_file = cargar_env()
    ruta_log = Path(obtener_config(["PATH_LOG_JUEGO", "GAME_LOG"], env_file, "juego.log"))
    dir_graficos = Path(obtener_config(["PATH_GRAFICOS_JUEGO"], env_file, "resultados/estadisticas_juego"))

    if not ruta_log.exists() or ruta_log.stat().st_size == 0:
        print(f"[ERROR] No existe o esta vacio el archivo de log del juego: {ruta_log}")
        return 1

    eventos, invalidas = parsear_log(ruta_log)
    if not eventos:
        print(f"[ERROR] No se pudieron extraer eventos validos con id_partida desde {ruta_log}")
        return 1

    partidas_ids = sorted({e["id_partida"] for e in eventos})
    equipos = sorted({e["equipo"] for e in eventos if e["equipo"] not in ("TODOS", "-", "")})
    jugadores = sorted({e["jugador"] for e in eventos if e["jugador"] not in ("SISTEMA", "-", "")})

    # Organizar eventos por partida
    por_partida = defaultdict(list)
    for e in eventos:
        por_partida[e["id_partida"]].append(e)

    # ── Estadistica 1: Jugadores unicos por equipo y partida ─────────────
    jugadores_equipo_partida = {}
    for pid in partidas_ids:
        por_eq = defaultdict(set)
        for e in por_partida[pid]:
            if e["jugador"] != "SISTEMA" and e["equipo"] in equipos:
                por_eq[e["equipo"]].add(e["jugador"])
        jugadores_equipo_partida[pid] = {eq: len(por_eq[eq]) for eq in equipos}

    # ── Estadistica 2: Partidas ganadas por equipo ───────────────────────
    victorias_equipo = Counter()
    for pid in partidas_ids:
        for e in por_partida[pid]:
            if e["accion"] == "FIN_PARTIDA" and "Ganador=" in e["valor"]:
                ganador = e["valor"].split("Ganador=", 1)[1].strip()
                if ganador:
                    victorias_equipo[ganador] += 1

    # ── Estadistica 3: Duracion de partidas finalizadas ──────────────────
    duraciones = []  # (id_partida, segundos)
    for pid in partidas_ids:
        t_inicio = None
        t_fin = None
        for e in por_partida[pid]:
            if e["accion"] == "INICIO_PARTIDA" and t_inicio is None:
                t_inicio = e["ts"]
            elif e["accion"] == "FIN_PARTIDA":
                t_fin = e["ts"]
        if t_inicio is not None and t_fin is not None:
            seg = max(0.0, (t_fin - t_inicio).total_seconds())
            duraciones.append((pid, seg))

    # ── Estadistica 4: Frecuencia de resultados del dado ─────────────────
    dados = Counter()
    for e in eventos:
        if e["accion"] == "LANZA_DADO":
            try:
                val = int(e["valor"])
                dados[val] += 1
            except ValueError:
                pass

    # ── Estadistica 5: Tiempo de respuesta de jugadores ──────────────────
    tiempos_respuesta = defaultdict(list)
    for pid in partidas_ids:
        turno_actual = {}  # jugador -> timestamp CAMBIO_TURNO
        for e in por_partida[pid]:
            if e["accion"] == "CAMBIO_TURNO":
                turno_actual[e["jugador"]] = e["ts"]
            elif e["accion"] == "LANZA_DADO":
                t0 = turno_actual.pop(e["jugador"], None)
                if t0 is not None:
                    dt = (e["ts"] - t0).total_seconds()
                    if dt >= 0:
                        tiempos_respuesta[e["jugador"]].append(dt)

    # Validar disponibilidad de datos por estadistica
    faltantes = []
    if not jugadores_equipo_partida or not equipos:
        faltantes.append("Estadistica 1 (Jugadores por equipo)")
    if sum(victorias_equipo.values()) == 0:
        faltantes.append("Estadistica 2 (Partidas ganadas)")
    if not duraciones:
        faltantes.append("Estadistica 3 (Duracion de partidas)")
    if not dados:
        faltantes.append("Estadistica 4 (Resultados del dado)")
    if not tiempos_respuesta:
        faltantes.append("Estadistica 5 (Tiempo de respuesta)")
    if faltantes:
        print(f"[AVISO] Faltan datos suficientes para: {', '.join(faltantes)}")

    dir_graficos.mkdir(parents=True, exist_ok=True)
    generados = []

    # 1. 01_jugadores_por_equipo.png
    if jugadores_equipo_partida and equipos:
        ruta = dir_graficos / "01_jugadores_por_equipo.png"
        x = np.arange(len(partidas_ids))
        ancho = 0.7 / max(1, len(equipos))
        colores = ["#2b6cb0", "#dd6b20", "#2f855a", "#805ad5"]

        fig, ax = plt.subplots(figsize=(max(9, len(partidas_ids) * 0.75), 5), dpi=130)
        for idx, eq in enumerate(equipos):
            vals = [jugadores_equipo_partida[pid].get(eq, 0) for pid in partidas_ids]
            offset = (idx - (len(equipos) - 1) / 2) * ancho
            bars = ax.bar(x + offset, vals, ancho, label=eq, color=colores[idx % len(colores)])
            for b in bars:
                h = b.get_height()
                if h > 0:
                    ax.annotate(f"{int(h)}", xy=(b.get_x() + b.get_width() / 2, h),
                                xytext=(0, 2), textcoords="offset points", ha="center", fontsize=8)
        ax.set_title("Jugadores únicos por equipo y partida", fontsize=13, pad=12)
        ax.set_xlabel("Partida")
        ax.set_ylabel("Cantidad de jugadores")
        ax.set_xticks(x)
        ax.set_xticklabels([f"P{pid}" for pid in partidas_ids])
        ax.set_ylim(0, max(3, max(max(v.values(), default=0) for v in jugadores_equipo_partida.values()) + 1))
        ax.grid(axis="y", linestyle="--", alpha=0.4)
        ax.legend()
        plt.tight_layout()
        plt.savefig(ruta)
        plt.close(fig)
        generados.append(ruta.name)

    # 2. 02_partidas_ganadas.png
    if sum(victorias_equipo.values()) > 0:
        ruta = dir_graficos / "02_partidas_ganadas.png"
        labels = list(victorias_equipo.keys())
        sizes = [victorias_equipo[k] for k in labels]
        colores = ["#2b6cb0", "#dd6b20", "#2f855a", "#805ad5"]

        fig, ax = plt.subplots(figsize=(7, 5.2), dpi=130)
        ax.pie(
            sizes,
            labels=[f"{lbl} ({cnt})" for lbl, cnt in zip(labels, sizes)],
            autopct="%1.1f%%",
            startangle=90,
            colors=colores[: len(labels)],
        )
        ax.set_title(f"Partidas ganadas por equipo (Total: {sum(sizes)} partidas)", fontsize=13, pad=12)
        plt.tight_layout()
        plt.savefig(ruta)
        plt.close(fig)
        generados.append(ruta.name)

    # 3. 03_duracion_partidas.png
    if duraciones:
        ruta = dir_graficos / "03_duracion_partidas.png"
        pids_d = [d[0] for d in duraciones]
        segs_d = [d[1] for d in duraciones]
        prom_seg = float(np.mean(segs_d))

        fig, ax = plt.subplots(figsize=(max(8.5, len(pids_d) * 0.7), 5), dpi=130)
        ax.plot(pids_d, segs_d, marker="o", linewidth=2, color="#2b6cb0", label="Duración")
        ax.axhline(prom_seg, linestyle="--", color="#dd6b20", label=f"Promedio ({prom_seg:.1f} s)")
        ax.set_title("Duración de partidas finalizadas", fontsize=13, pad=12)
        ax.set_xlabel("ID de Partida")
        ax.set_ylabel("Duración (segundos)")
        ax.set_xticks(pids_d)
        ax.set_xticklabels([f"P{p}" for p in pids_d])
        ax.grid(True, linestyle="--", alpha=0.4)
        ax.legend()
        for pid, val in zip(pids_d, segs_d):
            ax.annotate(f"{val:.0f}s", xy=(pid, val), xytext=(0, 6),
                        textcoords="offset points", ha="center", fontsize=8)
        plt.tight_layout()
        plt.savefig(ruta)
        plt.close(fig)
        generados.append(ruta.name)

    # 4. 04_resultados_dado.png
    if dados:
        ruta = dir_graficos / "04_resultados_dado.png"
        caras = sorted(dados.keys())
        freqs = [dados[c] for c in caras]

        fig, ax = plt.subplots(figsize=(8, 5), dpi=130)
        bars = ax.bar([str(c) for c in caras], freqs, color="#2b6cb0", width=0.6)
        ax.set_title("Frecuencia de resultados del lanzamiento de dado", fontsize=13, pad=12)
        ax.set_xlabel("Valor del dado")
        ax.set_ylabel("Frecuencia (tiros)")
        ax.grid(axis="y", linestyle="--", alpha=0.4)
        for b in bars:
            h = b.get_height()
            ax.annotate(f"{int(h)}", xy=(b.get_x() + b.get_width() / 2, h),
                        xytext=(0, 3), textcoords="offset points", ha="center", fontsize=8.5)
        plt.tight_layout()
        plt.savefig(ruta)
        plt.close(fig)
        generados.append(ruta.name)

    # 5. 05_tiempo_respuesta.png
    jugadores_resp = sorted(tiempos_respuesta.keys())
    if jugadores_resp:
        ruta = dir_graficos / "05_tiempo_respuesta.png"
        datos_resp = [tiempos_respuesta[j] for j in jugadores_resp]

        fig, ax = plt.subplots(figsize=(max(8.5, len(jugadores_resp) * 1.1), 5.2), dpi=130)
        usar_violin = all(len(d) >= 2 and len(set(d)) >= 2 for d in datos_resp)
        if usar_violin:
            vp = ax.violinplot(datos_resp, showmeans=True, showmedians=True)
            for body in vp["bodies"]:
                body.set_facecolor("#63b3ed")
                body.set_edgecolor("#2b6cb0")
                body.set_alpha(0.75)
        else:
            bp = ax.boxplot(datos_resp, patch_artist=True)
            for patch in bp["boxes"]:
                patch.set_facecolor("#63b3ed")
                patch.set_edgecolor("#2b6cb0")
        ax.set_title("Tiempo de respuesta de jugadores (LANZA_DADO - CAMBIO_TURNO)", fontsize=13, pad=12)
        ax.set_xlabel("Jugador")
        ax.set_ylabel("Tiempo de respuesta (segundos)")
        ax.set_xticks(range(1, len(jugadores_resp) + 1))
        ax.set_xticklabels(jugadores_resp, rotation=15, ha="right")
        ax.grid(axis="y", linestyle="--", alpha=0.4)
        plt.tight_layout()
        plt.savefig(ruta)
        plt.close(fig)
        generados.append(ruta.name)

    print("==========================================================")
    print("  RESUMEN DE ESTADISTICAS DEL JUEGO MULTIPLAYER")
    print("==========================================================")
    print(f"  Archivo procesado    : {ruta_log}")
    print(f"  Lineas ignoradas     : {invalidas}")
    print(f"  Partidas detectadas  : {len(partidas_ids)} (finalizadas: {len(duraciones)})")
    print(f"  Jugadores unicos     : {len(jugadores)} ({', '.join(jugadores)})")
    print(f"  Equipos              : {len(equipos)} ({', '.join(equipos)})")
    print(f"  Eventos procesados   : {len(eventos)}")
    print(f"  Estadisticas/graficos: {len(generados)} -> {', '.join(generados)}")
    print(f"  Ubicacion resultados : {dir_graficos}")
    print("==========================================================")
    return 0


if __name__ == "__main__":
    sys.exit(main())
