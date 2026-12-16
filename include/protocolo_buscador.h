#ifndef PROTOCOLO_BUSCADOR_H
#define PROTOCOLO_BUSCADOR_H

#include <string>
#include <vector>
#include <sstream>
#include <iomanip>
#include <cctype>
#include <cstdlib>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <windows.h>
#include <process.h>
typedef int socklen_t;
#else
#include <sys/socket.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <unistd.h>
typedef int SOCKET;
#define INVALID_SOCKET (-1)
#define SOCKET_ERROR (-1)
#define closesocket close
#endif

namespace BuscadorIPC {

struct ResultadoLibro {
    std::string libro;
    int score = 0;
};

struct RespuestaBuscador {
    std::string query;
    std::string origen_respuesta; // "CACHE" o "MOTOR_BUSQUEDA"
    double tiempo_cache_ms = 0.0;
    double tiempo_motor_ms = 0.0;
    double tiempo_total_ms = 0.0;
    int topk = 0;
    std::vector<ResultadoLibro> respuesta;
};

inline long obtenerPID() {
#ifdef _WIN32
    return static_cast<long>(_getpid());
#else
    return static_cast<long>(getpid());
#endif
}

inline bool initSockets() {
#ifdef _WIN32
    WSADATA wsaData;
    return WSAStartup(MAKEWORD(2, 2), &wsaData) == 0;
#else
    return true;
#endif
}

inline void cleanupSockets() {
#ifdef _WIN32
    WSACleanup();
#endif
}

inline bool sendAll(SOCKET sock, const std::string& data) {
    size_t total = 0;
    while (total < data.size()) {
        int sent = send(sock, data.data() + total, static_cast<int>(data.size() - total), 0);
        if (sent <= 0) return false;
        total += static_cast<size_t>(sent);
    }
    return true;
}

inline bool recvLine(SOCKET sock, std::string& outLine) {
    outLine.clear();
    char ch = 0;
    while (true) {
        int r = recv(sock, &ch, 1, 0);
        if (r <= 0) {
            return !outLine.empty();
        }
        if (ch == '\n') break;
        if (ch != '\r') outLine.push_back(ch);
    }
    return true;
}

inline SOCKET conectarTCP(const std::string& host, int port) {
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return INVALID_SOCKET;

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        closesocket(sock);
        return INVALID_SOCKET;
    }

    if (connect(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        closesocket(sock);
        return INVALID_SOCKET;
    }
    return sock;
}

inline SOCKET crearServidorTCP(const std::string& host, int port) {
    SOCKET sock = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (sock == INVALID_SOCKET) return INVALID_SOCKET;

    int opt = 1;
    setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(static_cast<uint16_t>(port));
    if (host.empty() || host == "0.0.0.0") {
        addr.sin_addr.s_addr = INADDR_ANY;
    } else if (inet_pton(AF_INET, host.c_str(), &addr.sin_addr) <= 0) {
        addr.sin_addr.s_addr = INADDR_ANY;
    }

    if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
        closesocket(sock);
        return INVALID_SOCKET;
    }

    if (listen(sock, SOMAXCONN) == SOCKET_ERROR) {
        closesocket(sock);
        return INVALID_SOCKET;
    }

    return sock;
}

inline bool pingServicio(const std::string& host, int port, long* outPid = nullptr) {
    SOCKET s = conectarTCP(host, port);
    if (s == INVALID_SOCKET) return false;
    bool ok = sendAll(s, "PING\n");
    std::string resp;
    if (ok && recvLine(s, resp) && resp.rfind("PONG|", 0) == 0) {
        if (outPid) {
            try {
                *outPid = std::stol(resp.substr(5));
            } catch (...) {
                *outPid = 0;
            }
        }
        closesocket(s);
        return true;
    }
    closesocket(s);
    return false;
}

inline bool enviarShutdown(const std::string& host, int port) {
    SOCKET s = conectarTCP(host, port);
    if (s == INVALID_SOCKET) return false;
    bool ok = sendAll(s, "SHUTDOWN\n");
    std::string resp;
    if (ok) recvLine(s, resp);
    closesocket(s);
    return ok;
}

inline std::string escaparJson(const std::string& s) {
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"':  out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b";  break;
            case '\f': out += "\\f";  break;
            case '\n': out += "\\n";  break;
            case '\r': out += "\\r";  break;
            case '\t': out += "\\t";  break;
            default:
                if (c < 0x20) {
                    std::ostringstream oss;
                    oss << "\\u" << std::hex << std::setw(4) << std::setfill('0') << static_cast<int>(c);
                    out += oss.str();
                } else {
                    out.push_back(static_cast<char>(c));
                }
        }
    }
    return out;
}

inline std::string formatearNumeroMs(double val) {
    std::ostringstream oss;
    if (val == 0.0) {
        return "0";
    }
    oss << std::fixed << std::setprecision(3) << val;
    std::string s = oss.str();
    // Quitar ceros decimales innecesarios dejando al menos un decimal si no es entero
    size_t dot = s.find('.');
    if (dot != std::string::npos) {
        while (s.size() > dot + 2 && s.back() == '0') {
            s.pop_back();
        }
        if (s.back() == '.') s.pop_back();
    }
    return s;
}

inline std::string serializarResultadosArrayJson(const std::vector<ResultadoLibro>& resultados, bool pretty = false) {
    std::ostringstream oss;
    if (resultados.empty()) {
        return "[]";
    }
    if (!pretty) {
        oss << "[";
        for (size_t i = 0; i < resultados.size(); ++i) {
            if (i > 0) oss << ",";
            oss << "{\"libro\":\"" << escaparJson(resultados[i].libro) << "\",\"score\":" << resultados[i].score << "}";
        }
        oss << "]";
    } else {
        oss << "[\n";
        for (size_t i = 0; i < resultados.size(); ++i) {
            oss << "    {\n";
            oss << "      \"libro\": \"" << escaparJson(resultados[i].libro) << "\",\n";
            oss << "      \"score\": " << resultados[i].score << "\n";
            oss << "    }" << (i + 1 < resultados.size() ? "," : "") << "\n";
        }
        oss << "  ]";
    }
    return oss.str();
}

inline std::string serializarRespuestaJson(const RespuestaBuscador& r, bool pretty = false) {
    std::ostringstream oss;
    if (!pretty) {
        oss << "{"
            << "\"query\":\"" << escaparJson(r.query) << "\","
            << "\"origen_respuesta\":\"" << escaparJson(r.origen_respuesta) << "\","
            << "\"tiempo_cache_ms\":" << formatearNumeroMs(r.tiempo_cache_ms) << ","
            << "\"tiempo_motor_ms\":" << formatearNumeroMs(r.tiempo_motor_ms) << ","
            << "\"tiempo_total_ms\":" << formatearNumeroMs(r.tiempo_total_ms) << ","
            << "\"topk\":" << r.topk << ","
            << "\"respuesta\":" << serializarResultadosArrayJson(r.respuesta, false)
            << "}";
    } else {
        oss << "{\n"
            << "  \"query\": \"" << escaparJson(r.query) << "\",\n"
            << "  \"origen_respuesta\": \"" << escaparJson(r.origen_respuesta) << "\",\n"
            << "  \"tiempo_cache_ms\": " << formatearNumeroMs(r.tiempo_cache_ms) << ",\n"
            << "  \"tiempo_motor_ms\": " << formatearNumeroMs(r.tiempo_motor_ms) << ",\n"
            << "  \"tiempo_total_ms\": " << formatearNumeroMs(r.tiempo_total_ms) << ",\n"
            << "  \"topk\": " << r.topk << ",\n"
            << "  \"respuesta\": " << serializarResultadosArrayJson(r.respuesta, true) << "\n"
            << "}";
    }
    return oss.str();
}

// ─── Parser JSON ligero para mensajes IPC del buscador ───
namespace JsonDetail {

inline void skipWs(const std::string& s, size_t& pos) {
    while (pos < s.size() && std::isspace(static_cast<unsigned char>(s[pos]))) pos++;
}

inline bool parseStringAt(const std::string& s, size_t& pos, std::string& out) {
    skipWs(s, pos);
    if (pos >= s.size() || s[pos] != '"') return false;
    pos++;
    out.clear();
    while (pos < s.size()) {
        char c = s[pos++];
        if (c == '"') return true;
        if (c == '\\' && pos < s.size()) {
            char esc = s[pos++];
            switch (esc) {
                case '"':  out.push_back('"');  break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/');  break;
                case 'b':  out.push_back('\b'); break;
                case 'f':  out.push_back('\f'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  out.push_back('\r'); break;
                case 't':  out.push_back('\t'); break;
                default:   out.push_back(esc);  break;
            }
        } else {
            out.push_back(c);
        }
    }
    return false;
}

inline bool parseNumberAt(const std::string& s, size_t& pos, double& out) {
    skipWs(s, pos);
    size_t start = pos;
    if (pos < s.size() && (s[pos] == '-' || s[pos] == '+')) pos++;
    while (pos < s.size() && (std::isdigit(static_cast<unsigned char>(s[pos])) || s[pos] == '.' || s[pos] == 'e' || s[pos] == 'E' || s[pos] == '-')) {
        pos++;
    }
    if (pos == start) return false;
    try {
        out = std::stod(s.substr(start, pos - start));
        return true;
    } catch (...) {
        return false;
    }
}

inline bool findKeyValuePos(const std::string& json, const std::string& key, size_t& valuePos) {
    std::string pattern = "\"" + key + "\"";
    size_t pos = 0;
    while (pos < json.size()) {
        if (json[pos] == '"') {
            size_t tmp = pos;
            std::string found;
            if (parseStringAt(json, tmp, found)) {
                skipWs(json, tmp);
                if (tmp < json.size() && json[tmp] == ':') {
                    if (found == key) {
                        valuePos = tmp + 1;
                        skipWs(json, valuePos);
                        return true;
                    }
                }
                pos = tmp;
                continue;
            }
        }
        pos++;
    }
    return false;
}

} // namespace JsonDetail

inline bool extraerCampoString(const std::string& json, const std::string& key, std::string& out) {
    size_t pos = 0;
    if (!JsonDetail::findKeyValuePos(json, key, pos)) return false;
    return JsonDetail::parseStringAt(json, pos, out);
}

inline bool extraerCampoDouble(const std::string& json, const std::string& key, double& out) {
    size_t pos = 0;
    if (!JsonDetail::findKeyValuePos(json, key, pos)) return false;
    return JsonDetail::parseNumberAt(json, pos, out);
}

inline bool extraerCampoInt(const std::string& json, const std::string& key, int& out) {
    double val = 0.0;
    if (!extraerCampoDouble(json, key, val)) return false;
    out = static_cast<int>(val + 0.5);
    return true;
}

inline bool extraerResultadosArray(const std::string& json, std::vector<ResultadoLibro>& out) {
    out.clear();
    size_t pos = 0;
    if (!JsonDetail::findKeyValuePos(json, "respuesta", pos)) return false;
    if (pos >= json.size() || json[pos] != '[') return false;
    pos++;

    while (pos < json.size()) {
        JsonDetail::skipWs(json, pos);
        if (pos >= json.size()) return false;
        if (json[pos] == ']') return true;
        if (json[pos] == ',') { pos++; continue; }
        if (json[pos] != '{') return false;

        // Extraer bloque de objeto
        size_t objEnd = pos + 1;
        bool inStr = false;
        int depth = 1;
        while (objEnd < json.size() && depth > 0) {
            char c = json[objEnd];
            if (inStr) {
                if (c == '\\' && objEnd + 1 < json.size()) {
                    objEnd += 2;
                    continue;
                }
                if (c == '"') inStr = false;
            } else {
                if (c == '"') inStr = true;
                else if (c == '{') depth++;
                else if (c == '}') depth--;
            }
            objEnd++;
        }
        std::string objStr = json.substr(pos, objEnd - pos);
        ResultadoLibro item;
        if (extraerCampoString(objStr, "libro", item.libro)) {
            extraerCampoInt(objStr, "score", item.score);
            out.push_back(item);
        }
        pos = objEnd;
    }
    return false;
}

inline bool deserializarRespuestaJson(const std::string& json, RespuestaBuscador& r) {
    extraerCampoString(json, "query", r.query);
    extraerCampoString(json, "origen_respuesta", r.origen_respuesta);
    extraerCampoDouble(json, "tiempo_cache_ms", r.tiempo_cache_ms);
    extraerCampoDouble(json, "tiempo_motor_ms", r.tiempo_motor_ms);
    extraerCampoDouble(json, "tiempo_total_ms", r.tiempo_total_ms);
    extraerCampoInt(json, "topk", r.topk);
    return extraerResultadosArray(json, r.respuesta);
}

} // namespace BuscadorIPC

#endif // PROTOCOLO_BUSCADOR_H
