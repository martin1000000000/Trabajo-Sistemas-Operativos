#include <iostream>
#include <fstream>
#include <string>
#include <vector>
#include <unordered_map>
#include <unordered_set>
#include <algorithm>
#include <chrono>
#include <cstdlib>

#include "utilidades.h"
#include "protocolo_buscador.h"

using namespace std;

struct Posteo {
    int idLibro;
    int frecuencia;
};

static bool cargarMapaLibros(const string& rutaMapa, unordered_map<int, string>& mapaLibros) {
    ifstream f(rutaMapa);
    if (!f.is_open()) return false;

    mapaLibros.clear();
    string linea;
    while (getline(f, linea)) {
        while (!linea.empty() && (linea.back() == '\r' || linea.back() == '\n')) linea.pop_back();
        if (linea.empty()) continue;

        size_t pos = linea.find(';');
        if (pos == string::npos) continue;

        try {
            int id = stoi(linea.substr(0, pos));
            string nombre = linea.substr(pos + 1);
            mapaLibros[id] = nombre;
        } catch (...) {
            continue;
        }
    }
    return !mapaLibros.empty();
}

static bool cargarIndiceInvertido(const string& rutaIndice, unordered_map<string, vector<Posteo>>& indice) {
    ifstream f(rutaIndice, ios::binary);
    if (!f.is_open()) return false;

    indice.clear();
    indice.reserve(150000);

    string linea;
    while (getline(f, linea)) {
        if (!linea.empty() && linea.back() == '\r') linea.pop_back();
        if (linea.empty()) continue;

        size_t semi = linea.find(';');
        if (semi == string::npos) continue;

        string palabra = linea.substr(0, semi);
        vector<Posteo> posteos;

        size_t pos = semi + 1;
        size_t len = linea.size();
        while (pos < len) {
            size_t openParen = linea.find('(', pos);
            if (openParen == string::npos) break;
            size_t comma = linea.find(',', openParen + 1);
            if (comma == string::npos) break;
            size_t closeParen = linea.find(')', comma + 1);
            if (closeParen == string::npos) break;

            int id = 0;
            int freq = 0;
            for (size_t k = openParen + 1; k < comma; ++k) {
                char ch = linea[k];
                if (ch >= '0' && ch <= '9') id = id * 10 + (ch - '0');
            }
            for (size_t k = comma + 1; k < closeParen; ++k) {
                char ch = linea[k];
                if (ch >= '0' && ch <= '9') freq = freq * 10 + (ch - '0');
            }
            if (id > 0 && freq > 0) {
                posteos.push_back({id, freq});
            }
            pos = closeParen + 1;
        }

        if (!posteos.empty()) {
            indice.emplace(move(palabra), move(posteos));
        }
    }
    return !indice.empty();
}

int main() {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
#endif

    // 1. Leer y validar variables de entorno
    string rutaIndice = obtenerVariableConFallback({"PATH_INDICE_INVERTIDO", "INDICE_FILE"});
    string rutaMapa = obtenerVariableConFallback({"PATH_MAPA_LIBROS", "MAPA_LIBROS_FILE"});
    string host = obtenerVariableEnvOConfig("BUSCADOR_HOST", "127.0.0.1", true);

    int topk = 0;
    if (!validarVariableEntero("TOPK", topk, 1, 1000)) {
        return 1;
    }

    int motorPort = 0;
    if (!validarVariableEntero("MOTOR_PORT", motorPort, 1024, 65535)) {
        return 1;
    }

    if (!validarArchivoLegible(rutaIndice, "Indice invertido") ||
        !validarArchivoLegible(rutaMapa, "Mapa de libros")) {
        return 1;
    }

    // 2. Cargar mapa e índice invertido en memoria
    unordered_map<int, string> mapaLibros;
    if (!cargarMapaLibros(rutaMapa, mapaLibros)) {
        cout << "[ERROR] [MOTOR] No se pudo cargar mapa de libros: " << rutaMapa << endl;
        return 1;
    }

    unordered_map<string, vector<Posteo>> indice;
    if (!cargarIndiceInvertido(rutaIndice, indice)) {
        cout << "[ERROR] [MOTOR] No se pudo cargar indice invertido: " << rutaIndice << endl;
        return 1;
    }

    if (!BuscadorIPC::initSockets()) {
        cout << "[ERROR] [MOTOR] Fallo al inicializar sockets." << endl;
        return 1;
    }

    SOCKET serverSock = BuscadorIPC::crearServidorTCP(host, motorPort);
    if (serverSock == INVALID_SOCKET) {
        cout << "[ERROR] [MOTOR] No se pudo escuchar en " << host << ":" << motorPort << endl;
        BuscadorIPC::cleanupSockets();
        return 1;
    }

    long pid = BuscadorIPC::obtenerPID();
    cout << "[MOTOR] PID: " << pid << " | Escuchando en " << host << ":" << motorPort
         << " | Palabras: " << indice.size() << " | Libros: " << mapaLibros.size()
         << " | TOPK=" << topk << endl;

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
                BuscadorIPC::sendAll(clientSock, "BYE\n");
                ejecutando = false;
                break;
            } else if (linea.rfind("QUERY|", 0) == 0) {
                string consultaRaw = linea.substr(6);
                auto t0 = chrono::steady_clock::now();

                vector<string> tokens = normalizarTokensUTF8(consultaRaw);
                unordered_set<string> terminosUnicos(tokens.begin(), tokens.end());

                unordered_map<int, int> scoresPorLibro;
                for (const auto& term : terminosUnicos) {
                    auto it = indice.find(term);
                    if (it != indice.end()) {
                        for (const auto& p : it->second) {
                            scoresPorLibro[p.idLibro] += p.frecuencia;
                        }
                    }
                }

                vector<pair<int, int>> ranking;
                ranking.reserve(scoresPorLibro.size());
                for (const auto& kv : scoresPorLibro) {
                    ranking.push_back(kv);
                }

                sort(ranking.begin(), ranking.end(), [](const pair<int, int>& a, const pair<int, int>& b) {
                    if (a.second != b.second) return a.second > b.second;
                    return a.first < b.first;
                });

                size_t limite = min(ranking.size(), static_cast<size_t>(topk));
                vector<BuscadorIPC::ResultadoLibro> resultados;
                resultados.reserve(limite);
                for (size_t i = 0; i < limite; ++i) {
                    int id = ranking[i].first;
                    auto itNombre = mapaLibros.find(id);
                    string nombre = (itNombre != mapaLibros.end()) ? itNombre->second : ("Libro_" + to_string(id));
                    resultados.push_back({nombre, ranking[i].second});
                }

                auto t1 = chrono::steady_clock::now();
                double tiempoMotorMs = chrono::duration<double, milli>(t1 - t0).count();

                ostringstream jsonMotor;
                jsonMotor << "{"
                          << "\"tiempo_motor_ms\":" << BuscadorIPC::formatearNumeroMs(tiempoMotorMs) << ","
                          << "\"topk\":" << topk << ","
                          << "\"respuesta\":" << BuscadorIPC::serializarResultadosArrayJson(resultados, false)
                          << "}\n";

                BuscadorIPC::sendAll(clientSock, jsonMotor.str());
            } else {
                BuscadorIPC::sendAll(clientSock, "{\"error\":\"comando_desconocido\"}\n");
            }
        }

        closesocket(clientSock);
    }

    closesocket(serverSock);
    BuscadorIPC::cleanupSockets();
    cout << "[MOTOR] Finalizado de forma controlada." << endl;
    return 0;
}
