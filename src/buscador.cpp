#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <chrono>
#include <thread>
#include <cstdlib>

#include "utilidades.h"
#include "protocolo_buscador.h"

#ifndef _WIN32
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

using namespace std;

struct ProcesoHijo {
    bool iniciadoPorNosotros = false;
#ifdef _WIN32
    PROCESS_INFORMATION pi{};
#else
    pid_t pid = -1;
#endif
};

static bool lanzarProcesoSegundoPlano(const string& ejecutable, ProcesoHijo& proc) {
    string exe = resolverRutaEjecutable(ejecutable);
#ifdef _WIN32
    STARTUPINFOA si{};
    si.cb = sizeof(si);
    si.dwFlags = STARTF_USESHOWWINDOW;
    si.wShowWindow = SW_HIDE;

    string cmd = "\"" + exe + "\"";
    vector<char> cmdBuf(cmd.begin(), cmd.end());
    cmdBuf.push_back('\0');

    if (!CreateProcessA(
            nullptr,
            cmdBuf.data(),
            nullptr,
            nullptr,
            FALSE,
            CREATE_NO_WINDOW,
            nullptr,
            nullptr,
            &si,
            &proc.pi)) {
        cout << "[ERROR] No se pudo iniciar el proceso '" << exe << "' (codigo " << GetLastError() << ")." << endl;
        return false;
    }
    proc.iniciadoPorNosotros = true;
    return true;
#else
    pid_t pid = fork();
    if (pid < 0) {
        cout << "[ERROR] Fallo fork() al iniciar '" << exe << "'." << endl;
        return false;
    }
    if (pid == 0) {
        freopen("/dev/null", "w", stdout);
        freopen("/dev/null", "w", stderr);
        execl(exe.c_str(), exe.c_str(), static_cast<char*>(nullptr));
        _exit(127);
    }
    proc.pid = pid;
    proc.iniciadoPorNosotros = true;
    return true;
#endif
}

static void esperarProcesoHijo(ProcesoHijo& proc) {
    if (!proc.iniciadoPorNosotros) return;
#ifdef _WIN32
    if (proc.pi.hProcess) {
        if (WaitForSingleObject(proc.pi.hProcess, 5000) == WAIT_TIMEOUT) {
            TerminateProcess(proc.pi.hProcess, 1);
        }
        CloseHandle(proc.pi.hThread);
        CloseHandle(proc.pi.hProcess);
        proc.pi.hProcess = nullptr;
        proc.pi.hThread = nullptr;
    }
#else
    if (proc.pid > 0) {
        int status = 0;
        waitpid(proc.pid, &status, 0);
        proc.pid = -1;
    }
#endif
    proc.iniciadoPorNosotros = false;
}

static bool esperarServicioListo(const string& host, int port, int maxIntentosMs, long* outPid = nullptr) {
    int transcurrido = 0;
    const int pasoMs = 100;
    while (transcurrido < maxIntentosMs) {
        if (BuscadorIPC::pingServicio(host, port, outPid)) {
            return true;
        }
        this_thread::sleep_for(chrono::milliseconds(pasoMs));
        transcurrido += pasoMs;
    }
    return false;
}

static void registrarConsultaJsonl(
    const string& rutaLog,
    long pid,
    const BuscadorIPC::RespuestaBuscador& resp
) {
    asegurarDirectorioPadre(rutaLog);
    ofstream f(rutaLog, ios::app);
    if (!f.is_open()) {
        cout << "[AVISO] No se pudo escribir en el log del buscador: " << rutaLog << endl;
        return;
    }
    f << "{"
      << "\"timestamp\":\"" << BuscadorIPC::escaparJson(obtenerTimestampActual()) << "\","
      << "\"pid\":" << pid << ","
      << "\"query\":\"" << BuscadorIPC::escaparJson(resp.query) << "\","
      << "\"origen_respuesta\":\"" << BuscadorIPC::escaparJson(resp.origen_respuesta) << "\","
      << "\"tiempo_cache_ms\":" << BuscadorIPC::formatearNumeroMs(resp.tiempo_cache_ms) << ","
      << "\"tiempo_motor_ms\":" << BuscadorIPC::formatearNumeroMs(resp.tiempo_motor_ms) << ","
      << "\"tiempo_total_ms\":" << BuscadorIPC::formatearNumeroMs(resp.tiempo_total_ms) << ","
      << "\"topk\":" << resp.topk << ","
      << "\"cantidad_resultados\":" << resp.respuesta.size()
      << "}\n";
    f.close();
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    // 1. Validar configuración y archivos requeridos
    string rutaIndice = obtenerVariableConFallback({"PATH_INDICE_INVERTIDO", "INDICE_FILE"});
    string rutaMapa = obtenerVariableConFallback({"PATH_MAPA_LIBROS", "MAPA_LIBROS_FILE"});
    string exeCache = obtenerVariableEnvOConfig("PATH_CACHE", "", true);
    string exeMotor = obtenerVariableEnvOConfig("PATH_MOTOR_BUSQUEDA", "", true);
    string rutaLog = obtenerVariableEnvOConfig("PATH_LOG_BUSCADOR", "", true);
    string scriptAnalisis = obtenerVariableEnvOConfig("PATH_ANALISIS_BUSCADOR", "", true);
    string pythonCmd = obtenerVariableEnvOConfig("PYTHON_CMD", "python", true);
    string host = obtenerVariableEnvOConfig("BUSCADOR_HOST", "127.0.0.1", true);

    int cacheSize = 0;
    int topk = 0;
    int cachePort = 0;
    int motorPort = 0;
    if (!validarVariableEntero("CACHE_SIZE", cacheSize, 1, 1000000) ||
        !validarVariableEntero("TOPK", topk, 1, 1000) ||
        !validarVariableEntero("CACHE_PORT", cachePort, 1024, 65535) ||
        !validarVariableEntero("MOTOR_PORT", motorPort, 1024, 65535)) {
        return 1;
    }

    if (exeCache.empty() || exeMotor.empty() || rutaLog.empty()) {
        cout << "[ERROR] Faltan variables PATH_CACHE, PATH_MOTOR_BUSQUEDA o PATH_LOG_BUSCADOR." << endl;
        return 1;
    }

    if (!validarArchivoLegible(rutaIndice, "Indice invertido") ||
        !validarArchivoLegible(rutaMapa, "Mapa de libros")) {
        return 1;
    }

    if (!BuscadorIPC::initSockets()) {
        cout << "[ERROR] No se pudo inicializar subsistema de sockets." << endl;
        return 1;
    }

    long miPid = BuscadorIPC::obtenerPID();
    cout << "BUSCADOR SistOpe" << endl;
    cout << "PID: " << miPid << endl;

    // 2. Iniciar MOTOR y CACHE si no están activos
    ProcesoHijo procMotor, procCache;
    long pidMotor = 0, pidCache = 0;

    if (!BuscadorIPC::pingServicio(host, motorPort, &pidMotor)) {
        cout << "[INFO] Iniciando motor de busqueda e indexando en memoria..." << endl;
        if (!lanzarProcesoSegundoPlano(exeMotor, procMotor) ||
            !esperarServicioListo(host, motorPort, 30000, &pidMotor)) {
            cout << "[ERROR] El motor de busqueda no respondio a tiempo." << endl;
            esperarProcesoHijo(procMotor);
            BuscadorIPC::cleanupSockets();
            return 1;
        }
    }

    if (!BuscadorIPC::pingServicio(host, cachePort, &pidCache)) {
        if (!lanzarProcesoSegundoPlano(exeCache, procCache) ||
            !esperarServicioListo(host, cachePort, 5000, &pidCache)) {
            cout << "[ERROR] El proceso CACHE no respondio a tiempo." << endl;
            BuscadorIPC::enviarShutdown(host, motorPort);
            esperarProcesoHijo(procCache);
            esperarProcesoHijo(procMotor);
            BuscadorIPC::cleanupSockets();
            return 1;
        }
    }

    cout << "[IPC] Conectado -> CACHE (PID: " << pidCache << ", puerto " << cachePort
         << ", CACHE_SIZE=" << cacheSize << ") | MOTOR (PID: " << pidMotor
         << ", puerto " << motorPort << ", TOPK=" << topk << ")" << endl;

    // 3. Conectar al proceso CACHE y atender consultas interactivas
    SOCKET cacheSock = BuscadorIPC::conectarTCP(host, cachePort);
    if (cacheSock == INVALID_SOCKET) {
        cout << "[ERROR] No se pudo conectar con CACHE en " << host << ":" << cachePort << endl;
        BuscadorIPC::enviarShutdown(host, cachePort);
        esperarProcesoHijo(procCache);
        esperarProcesoHijo(procMotor);
        BuscadorIPC::cleanupSockets();
        return 1;
    }

    bool primeraConsulta = true;
    int consultasRealizadas = 0;
    string consulta;

    while (true) {
        if (primeraConsulta) {
            cout << "Ingrese consulta (o 'salir' para terminar): ";
        } else {
            cout << "Ingrese nueva consulta (o 'salir' para terminar): ";
        }

        if (!getline(cin, consulta)) {
            cout << endl;
            break;
        }

        while (!consulta.empty() && (consulta.back() == '\r' || consulta.back() == '\n')) {
            consulta.pop_back();
        }
        while (!consulta.empty() && consulta.front() == ' ') {
            consulta.erase(consulta.begin());
        }
        while (!consulta.empty() && consulta.back() == ' ') {
            consulta.pop_back();
        }

        if (consulta == "salir" || consulta == "exit") {
            break;
        }
        if (consulta.empty()) {
            cout << "[AVISO] Ingrese al menos una palabra para buscar." << endl;
            continue;
        }
        primeraConsulta = false;

        auto tTotal0 = chrono::steady_clock::now();
        string req = "QUERY|" + consulta + "\n";
        string respStr;
        if (!BuscadorIPC::sendAll(cacheSock, req) || !BuscadorIPC::recvLine(cacheSock, respStr)) {
            cout << "[ERROR] Se perdio la comunicacion IPC con CACHE." << endl;
            break;
        }
        auto tTotal1 = chrono::steady_clock::now();
        double tiempoTotalMs = chrono::duration<double, milli>(tTotal1 - tTotal0).count();

        BuscadorIPC::RespuestaBuscador resp;
        if (!BuscadorIPC::deserializarRespuestaJson(respStr, resp)) {
            cout << "[ERROR] Respuesta invalida recibida desde CACHE: " << respStr << endl;
            continue;
        }
        resp.tiempo_total_ms = max(tiempoTotalMs, resp.tiempo_cache_ms + resp.tiempo_motor_ms);

        cout << BuscadorIPC::serializarRespuestaJson(resp, true) << endl;

        registrarConsultaJsonl(rutaLog, miPid, resp);
        consultasRealizadas++;
    }

    // 4. Finalización controlada de procesos y recursos
    BuscadorIPC::sendAll(cacheSock, "SHUTDOWN\n");
    string bye;
    BuscadorIPC::recvLine(cacheSock, bye);
    closesocket(cacheSock);

    esperarProcesoHijo(procCache);
    esperarProcesoHijo(procMotor);
    BuscadorIPC::cleanupSockets();

    cout << "[INFO] Procesos del buscador cerrados de forma controlada." << endl;

    // 5. Invocar automáticamente análisis Python de rendimiento de caché si hubo consultas
    if (consultasRealizadas > 0 && !scriptAnalisis.empty() &&
        validarArchivoLegible(scriptAnalisis, "Script de analisis del buscador", false)) {
        cout << "[INFO] Generando grafico de rendimiento de cache..." << endl;
        string cmdPy = pythonCmd + " \"" + scriptAnalisis + "\"";
        int rc = system(cmdPy.c_str());
        if (rc != 0) {
            cout << "[AVISO] El script de analisis del buscador retorno codigo " << rc << "." << endl;
        }
    }

    return 0;
}
