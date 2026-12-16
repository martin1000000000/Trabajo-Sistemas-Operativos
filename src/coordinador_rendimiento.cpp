#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <iomanip>
#include <algorithm>
#include <filesystem>
#include <cstdlib>

#ifdef _WIN32
#include <windows.h>
#endif

#include "utilidades.h"

using namespace std;
namespace fs = std::filesystem;

static bool asignarEnvProceso(const string& clave, const string& valor) {
#ifdef _WIN32
    return _putenv_s(clave.c_str(), valor.c_str()) == 0;
#else
    return setenv(clave.c_str(), valor.c_str(), 1) == 0;
#endif
}

static int contarLibrosDisponibles(const string& carpetaLibros) {
    int count = 0;
    error_code ec;
    if (!fs::exists(carpetaLibros, ec) || !fs::is_directory(carpetaLibros, ec)) {
        return 0;
    }
    for (const auto& entry : fs::directory_iterator(carpetaLibros, ec)) {
        if (entry.is_regular_file()) {
            string ext = entry.path().extension().string();
            transform(ext.begin(), ext.end(), ext.begin(), ::tolower);
            string filename = entry.path().filename().string();
            if (ext == ".txt" && filename != "ENLACE_A_LIBROS.txt") {
                count++;
            }
        }
    }
    return count;
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    cout << "==========================================================" << endl;
    cout << "  COORDINADOR DE RENDIMIENTO DEL INDICE INVERTIDO PARALELO" << endl;
    cout << "==========================================================" << endl;

    string carpetaLibros = obtenerVariableEnvOConfig("LIBROS_DIR");
    string generadorExe = obtenerVariableEnvOConfig("PATH_GENERADOR_INDICE", "", true);
    string rutaLog = obtenerVariableEnvOConfig("PATH_LOG_RENDIMIENTO", "", true);
    string scriptPython = obtenerVariableEnvOConfig("PATH_PYTHON_RENDIMIENTO", "", true);
    string dirGraficos = obtenerVariableEnvOConfig("PATH_GRAFICOS_RENDIMIENTO", "", true);
    string pythonCmd = obtenerVariableEnvOConfig("PYTHON_CMD", "python", true);

    if (carpetaLibros.empty() || generadorExe.empty() || rutaLog.empty() ||
        scriptPython.empty() || dirGraficos.empty()) {
        cout << "[ERROR] Faltan variables de entorno requeridas para el analisis de rendimiento." << endl;
        return 1;
    }

    string exeResuelto = resolverRutaEjecutable(generadorExe);
    if (!validarArchivoLegible(exeResuelto, "Ejecutable generador del indice") ||
        !validarArchivoLegible(scriptPython, "Script Python de rendimiento", false)) {
        return 1;
    }

    int totalLibros = contarLibrosDisponibles(carpetaLibros);
    if (totalLibros <= 0) {
        cout << "[ERROR] No se encontraron libros (*.txt) en '" << carpetaLibros << "'." << endl;
        return 1;
    }

    const int CANT_THREADS[] = {1, 2, 4, 8, 16};
    const int numConfigs = static_cast<int>(sizeof(CANT_THREADS) / sizeof(CANT_THREADS[0]));

    asegurarDirectorioPadre(rutaLog);
    ofstream fLog(rutaLog, ios::trunc);
    if (!fLog.is_open()) {
        cout << "[ERROR] No se pudo crear el log de rendimiento: " << rutaLog << endl;
        return 1;
    }
    fLog << "id;inicio;termino;threads;libros;tiempo_s\n";
    fLog.close();

    cout << "[CONFIG] Libros a procesar : " << totalLibros << endl;
    cout << "[CONFIG] Generador         : " << exeResuelto << endl;
    cout << "[CONFIG] Log de salida     : " << rutaLog << endl;
    cout << "[CONFIG] Graficos PNG      : " << dirGraficos << endl;
    cout << "----------------------------------------------------------" << endl;

    int exitosas = 0;
    for (int i = 0; i < numConfigs; ++i) {
        int threads = CANT_THREADS[i];
        int runId = i + 1;

        asignarEnvProceso("N_THREADS", to_string(threads));

        string tsInicio = obtenerTimestampActual();
        auto t0 = chrono::steady_clock::now();

        cout << "\n[RUN " << runId << "/" << numConfigs << "] Ejecutando con N_THREADS=" << threads << "..." << endl;
#ifdef _WIN32
        string cmd = "\"" + exeResuelto + "\" >nul";
#else
        string cmd = "\"" + exeResuelto + "\" >/dev/null";
#endif
        int rc = system(cmd.c_str());

        auto t1 = chrono::steady_clock::now();
        string tsFin = obtenerTimestampActual();
        double elapsedSec = chrono::duration<double>(t1 - t0).count();

        if (rc != 0) {
            cout << "[ERROR] La ejecucion #" << runId << " (N_THREADS=" << threads
                 << ") fallo con codigo " << rc << "." << endl;
            return 1;
        }

        ofstream fAppend(rutaLog, ios::app);
        if (!fAppend.is_open()) {
            cout << "[ERROR] No se pudo escribir en " << rutaLog << endl;
            return 1;
        }
        fAppend << runId << ";" << tsInicio << ";" << tsFin << ";"
                << threads << ";" << totalLibros << ";"
                << fixed << setprecision(4) << elapsedSec << "\n";
        fAppend.close();

        cout << "[RUN " << runId << "/" << numConfigs << "] Completado en "
             << fixed << setprecision(4) << elapsedSec << " s." << endl;
        exitosas++;
    }

    cout << "\n----------------------------------------------------------" << endl;
    cout << "[INFO] Invocando analisis Python automaticamente..." << endl;
    string cmdPy = pythonCmd + " \"" + scriptPython + "\"";
    int rcPy = system(cmdPy.c_str());
    if (rcPy != 0) {
        cout << "[ERROR] El programa Python de rendimiento fallo con codigo " << rcPy << "." << endl;
        return 1;
    }

    cout << "\n==========================================================" << endl;
    cout << "  RESUMEN FINAL - RENDIMIENTO DEL INDICE INVERTIDO" << endl;
    cout << "==========================================================" << endl;
    cout << "  Ejecuciones completadas : " << exitosas << endl;
    cout << "  Libros procesados/corrida: " << totalLibros << endl;
    cout << "  Configuraciones threads  : 1, 2, 4, 8, 16" << endl;
    cout << "  Archivo de log           : " << rutaLog << endl;
    cout << "  Carpeta de graficos PNG  : " << dirGraficos << endl;
    cout << "==========================================================" << endl;
    return 0;
}
