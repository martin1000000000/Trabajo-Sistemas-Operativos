#include <iostream>
#include <string>
#include <list>
#include <unordered_map>
#include <algorithm>
#include <chrono>
#include <cctype>

#include "utilidades.h"
#include "protocolo_buscador.h"

using namespace std;

struct EntradaCache {
    string key;
    int topk = 0;
    vector<BuscadorIPC::ResultadoLibro> respuesta;
};

static string normalizarClaveConsulta(const string& consulta) {
    vector<string> tokens = normalizarTokensUTF8(consulta);
    if (!tokens.empty()) {
        string joined;
        for (size_t i = 0; i < tokens.size(); ++i) {
            if (i > 0) joined += ' ';
            joined += tokens[i];
        }
        return joined;
    }
    string fallback;
    for (unsigned char c : consulta) {
        if (!isspace(c)) {
            fallback.push_back(static_cast<char>(tolower(c)));
        }
    }
    return fallback;
}

class MemoriaCache {
public:
    MemoriaCache(size_t capacidad, const string& politica)
        : capacidad_(capacidad), politica_(politica) {}

    bool buscar(const string& key, EntradaCache& salida) {
        auto it = mapa_.find(key);
        if (it == mapa_.end()) {
            return false;
        }
        if (politica_ == "LRU") {
            // Mover el elemento consultado al frente (más reciente)
            lista_.splice(lista_.begin(), lista_, it->second);
        }
        salida = *(it->second);
        return true;
    }

    void insertar(const string& key, int topk, const vector<BuscadorIPC::ResultadoLibro>& respuesta) {
        auto it = mapa_.find(key);
        if (it != mapa_.end()) {
            it->second->topk = topk;
            it->second->respuesta = respuesta;
            if (politica_ == "LRU") {
                lista_.splice(lista_.begin(), lista_, it->second);
            }
            return;
        }

        if (lista_.size() >= capacidad_) {
            // Desalojar el elemento más antiguo (FIFO) o menos usado recientemente (LRU)
            const string& claveVieja = lista_.back().key;
            mapa_.erase(claveVieja);
            lista_.pop_back();
        }

        lista_.push_front({key, topk, respuesta});
        mapa_[key] = lista_.begin();
    }

private:
    size_t capacidad_;
    string politica_;
    list<EntradaCache> lista_;
    unordered_map<string, list<EntradaCache>::iterator> mapa_;
};

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    // 1. Validar variables de entorno
    int cacheSize = 0;
    if (!validarVariableEntero("CACHE_SIZE", cacheSize, 1, 1000000)) {
        return 1;
    }

    int cachePort = 0;
    int motorPort = 0;
    if (!validarVariableEntero("CACHE_PORT", cachePort, 1024, 65535) ||
        !validarVariableEntero("MOTOR_PORT", motorPort, 1024, 65535)) {
        return 1;
    }

    string host = obtenerVariableEnvOConfig("BUSCADOR_HOST", "127.0.0.1", true);
    string politica = obtenerVariableEnvOConfig("CACHE_POLICY", "LRU", true);
    transform(politica.begin(), politica.end(), politica.begin(), ::toupper);
    if (politica != "LRU" && politica != "FIFO") {
        politica = "LRU";
    }

    if (!BuscadorIPC::initSockets()) {
        cout << "[ERROR] [CACHE] Fallo al inicializar sockets." << endl;
        return 1;
    }

    SOCKET serverSock = BuscadorIPC::crearServidorTCP(host, cachePort);
    if (serverSock == INVALID_SOCKET) {
        cout << "[ERROR] [CACHE] No se pudo escuchar en " << host << ":" << cachePort << endl;
        BuscadorIPC::cleanupSockets();
        return 1;
    }

    long pid = BuscadorIPC::obtenerPID();
    cout << "[CACHE] PID: " << pid << " | Escuchando en " << host << ":" << cachePort
         << " | Motor: " << host << ":" << motorPort
         << " | CACHE_SIZE=" << cacheSize << " | Politica=" << politica << endl;

    MemoriaCache cache(static_cast<size_t>(cacheSize), politica);

    bool ejecutando = true;
    while (ejecutando) {
        sockaddr_in clientAddr{};
        socklen_t clientLen = sizeof(clientAddr);
        SOCKET clientSock = accept(serverSock, reinterpret_cast<sockaddr*>(&clientAddr), &clientLen);
        if (clientSock == INVALID_SOCKET) continue;

        string linea;
        while (BuscadorIPC::recvLine(clientSock, linea)) {
            if (linea == "PING") {
                BuscadorIPC::sendAll(clientSock, "PONG|" + to_string(pid) + "\n");
            } else if (linea == "SHUTDOWN") {
                BuscadorIPC::enviarShutdown(host, motorPort);
                BuscadorIPC::sendAll(clientSock, "BYE\n");
                ejecutando = false;
                break;
            } else if (linea.rfind("QUERY|", 0) == 0) {
                string consultaOriginal = linea.substr(6);
                string clave = normalizarClaveConsulta(consultaOriginal);

                EntradaCache hitEntry;
                auto tLookup0 = chrono::steady_clock::now();
                bool esHit = !clave.empty() && cache.buscar(clave, hitEntry);
                auto tLookup1 = chrono::steady_clock::now();
                double tiempoCacheMs = chrono::duration<double, milli>(tLookup1 - tLookup0).count();

                BuscadorIPC::RespuestaBuscador resp;
                resp.query = consultaOriginal;
                resp.tiempo_total_ms = 0.0; // Lo mide y completa el proceso BUSCADOR

                if (esHit) {
                    resp.origen_respuesta = "CACHE";
                    resp.tiempo_cache_ms = tiempoCacheMs;
                    resp.tiempo_motor_ms = 0.0;
                    resp.topk = hitEntry.topk;
                    resp.respuesta = hitEntry.respuesta;
                } else {
                    // Consultar al Motor de Búsqueda (sin incluir este tiempo en tiempo_cache_ms)
                    SOCKET motorSock = BuscadorIPC::conectarTCP(host, motorPort);
                    if (motorSock == INVALID_SOCKET) {
                        BuscadorIPC::sendAll(clientSock, "{\"error\":\"motor_no_disponible\"}\n");
                        continue;
                    }

                    string reqMotor = "QUERY|" + consultaOriginal + "\n";
                    string respMotorStr;
                    if (!BuscadorIPC::sendAll(motorSock, reqMotor) || !BuscadorIPC::recvLine(motorSock, respMotorStr)) {
                        closesocket(motorSock);
                        BuscadorIPC::sendAll(clientSock, "{\"error\":\"error_comunicacion_motor\"}\n");
                        continue;
                    }
                    closesocket(motorSock);

                    double tiempoMotorMs = 0.0;
                    int topk = 0;
                    vector<BuscadorIPC::ResultadoLibro> resultados;
                    BuscadorIPC::extraerCampoDouble(respMotorStr, "tiempo_motor_ms", tiempoMotorMs);
                    BuscadorIPC::extraerCampoInt(respMotorStr, "topk", topk);
                    BuscadorIPC::extraerResultadosArray(respMotorStr, resultados);

                    // Medir tiempo local de almacenamiento en caché
                    if (!clave.empty()) {
                        auto tIns0 = chrono::steady_clock::now();
                        cache.insertar(clave, topk, resultados);
                        auto tIns1 = chrono::steady_clock::now();
                        tiempoCacheMs += chrono::duration<double, milli>(tIns1 - tIns0).count();
                    }

                    resp.origen_respuesta = "MOTOR_BUSQUEDA";
                    resp.tiempo_cache_ms = tiempoCacheMs;
                    resp.tiempo_motor_ms = tiempoMotorMs;
                    resp.topk = topk;
                    resp.respuesta = move(resultados);
                }

                string jsonCompacto = BuscadorIPC::serializarRespuestaJson(resp, false) + "\n";
                BuscadorIPC::sendAll(clientSock, jsonCompacto);
            } else {
                BuscadorIPC::sendAll(clientSock, "{\"error\":\"comando_desconocido\"}\n");
            }
        }

        closesocket(clientSock);
    }

    closesocket(serverSock);
    BuscadorIPC::cleanupSockets();
    cout << "[CACHE] Finalizado de forma controlada." << endl;
    return 0;
}
