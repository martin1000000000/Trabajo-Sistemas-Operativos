#include "utilidades.h"
#include <iostream>
#include <fstream>
#include <sstream>
#include <cstdlib>
#include <cctype>
#include <chrono>
#include <ctime>
#include <iomanip>
#include <filesystem>

using namespace std;
namespace fs = std::filesystem;

// ─── Leer variable desde archivo .env ─────────────────────
string leerVariableEnv(const string& nombreVariable, bool silencioso) {
    ifstream archivo(".env");
    string linea;

    if (!archivo.is_open()) {
        if (!silencioso) {
            cout << "[ERROR] No se pudo abrir el archivo .env" << endl;
        }
        return "";
    }

    while (getline(archivo, linea)) {
        // Ignorar líneas vacías o comentarios
        if (linea.empty() || linea[0] == '#') continue;

        // Buscar el separador '='
        size_t pos = linea.find('=');
        if (pos != string::npos) {
            string clave = linea.substr(0, pos);
            string valor = linea.substr(pos + 1);

            // Eliminar espacios al inicio y final
            while (!clave.empty() && (clave.back() == ' ' || clave.back() == '\t')) clave.pop_back();
            while (!clave.empty() && (clave.front() == ' ' || clave.front() == '\t')) clave.erase(clave.begin());
            while (!valor.empty() && (valor.front() == ' ' || valor.front() == '\t')) valor.erase(valor.begin());
            while (!valor.empty() && (valor.back() == '\r' || valor.back() == '\n' || valor.back() == ' ' || valor.back() == '\t')) valor.pop_back();

            if (clave == nombreVariable) {
                archivo.close();
                return valor;
            }
        }
    }

    archivo.close();
    if (!silencioso) {
        cout << "[AVISO] Variable '" << nombreVariable << "' no encontrada en .env" << endl;
    }
    return "";
}

// ─── Leer un entero con validación ────────────────────────
int leerEntero(const string& mensaje) {
    string linea;
    int valor;
    while (true) {
        cout << mensaje;
        if (!getline(cin, linea)) {
            return 0;
        }

        stringstream ss(linea);
        char sobrante;
        if ((ss >> valor) && !(ss >> sobrante)) {
            return valor;
        }

        cout << "[ERROR] Debe ingresar un numero entero." << endl;
    }
}

// ─── Leer un número real con validación ───────────────────
double leerReal(const string& mensaje) {
    string linea;
    double valor;
    while (true) {
        cout << mensaje;
        if (!getline(cin, linea)) {
            return 0.0;
        }

        stringstream ss(linea);
        char sobrante;
        if ((ss >> valor) && !(ss >> sobrante)) {
            return valor;
        }

        cout << "[ERROR] Debe ingresar un numero real." << endl;
    }
}

// ─── Limpiar pantalla ─────────────────────────────────────
void limpiarPantalla() {
    #ifdef _WIN32
        system("cls");
    #else
        system("clear");
    #endif
}

// ─── Pausar consola ───────────────────────────────────────
void pausar() {
    cout << endl << "Presione Enter para continuar...";
    cin.ignore(10000, '\n');
}

// ─── Función auxiliar para contar en un archivo ───────────
void conteoTexto(const string& filename) {
    ifstream file(filename);
    if (!file.is_open()) {
        cout << "[ERROR] No se pudo abrir el archivo: " << filename << endl;
        return;
    }

    int vocales = 0, consonantes = 0, especiales = 0, palabras = 0;
    char c;
    bool inWord = false;

    while (file.get(c)) {
        if (isalpha(static_cast<unsigned char>(c))) {
            char lower_c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
            if (lower_c == 'a' || lower_c == 'e' || lower_c == 'i' || lower_c == 'o' || lower_c == 'u') {
                vocales++;
            } else {
                consonantes++;
            }
            if (!inWord) {
                palabras++;
                inWord = true;
            }
        } else {
            if (isspace(static_cast<unsigned char>(c))) {
                inWord = false;
            } else {
                especiales++;
                if (!inWord) {
                    palabras++;
                    inWord = true;
                }
            }
        }
    }

    cout << "--- Resultados Conteo ---" << endl;
    cout << "Vocales: " << vocales << endl;
    cout << "Consonantes: " << consonantes << endl;
    cout << "Caracteres especiales: " << especiales << endl;
    cout << "Palabras: " << palabras << endl;
    cout << "-------------------------" << endl;
}

// ─── Verifica si un string es palíndromo ──────────────────
bool esPalindromo(const string& str) {
    string cleaned = "";
    for (char c : str) {
        if (isalnum(static_cast<unsigned char>(c))) {
            cleaned += static_cast<char>(tolower(static_cast<unsigned char>(c)));
        }
    }
    int i = 0;
    int j = static_cast<int>(cleaned.length()) - 1;
    while (i < j) {
        if (cleaned[i] != cleaned[j]) return false;
        i++;
        j--;
    }
    return true;
}

// ─── Obtener variable desde getenv() o .env ───────────────
string obtenerVariableEnvOConfig(const string& nombreVariable, const string& valorDefecto, bool silencioso) {
    const char* envVal = getenv(nombreVariable.c_str());
    if (envVal != nullptr && string(envVal).length() > 0) {
        return string(envVal);
    }
    string val = leerVariableEnv(nombreVariable, silencioso);
    if (!val.empty()) {
        return val;
    }
    return valorDefecto;
}

// ─── Obtener variable probando múltiples nombres ──────────
string obtenerVariableConFallback(const vector<string>& nombres, const string& valorDefecto) {
    for (const auto& nombre : nombres) {
        const char* envVal = getenv(nombre.c_str());
        if (envVal != nullptr && string(envVal).length() > 0) {
            return string(envVal);
        }
    }
    for (const auto& nombre : nombres) {
        string val = leerVariableEnv(nombre, true);
        if (!val.empty()) {
            return val;
        }
    }
    return valorDefecto;
}

// ─── Validar variable de entorno como entero ──────────────
bool validarVariableEntero(const string& nombreVariable, int& salida, int minimo, int maximo) {
    string valStr = obtenerVariableEnvOConfig(nombreVariable, "");
    if (valStr.empty()) {
        cout << "[ERROR] Variable de entorno '" << nombreVariable << "' no esta definida." << endl;
        return false;
    }
    try {
        size_t idx = 0;
        int num = stoi(valStr, &idx);
        if (idx != valStr.size()) {
            cout << "[ERROR] Variable '" << nombreVariable << "' ('" << valStr << "') tiene formato numerico invalido." << endl;
            return false;
        }
        if (num < minimo || num > maximo) {
            cout << "[ERROR] Variable '" << nombreVariable << "' debe estar entre " << minimo << " y " << maximo << " (recibido: " << num << ")." << endl;
            return false;
        }
        salida = num;
        return true;
    } catch (...) {
        cout << "[ERROR] Variable '" << nombreVariable << "' ('" << valStr << "') no es un entero valido." << endl;
        return false;
    }
}

// ─── Resolver ruta de ejecutable multiplataforma ──────────
string resolverRutaEjecutable(const string& ruta) {
    if (ruta.empty()) return "";
#ifdef _WIN32
    return ruta;
#else
    string res = ruta;
    if (res.size() > 4 && res.substr(res.size() - 4) == ".exe") {
        res = res.substr(0, res.size() - 4);
    }
    if (res.find('/') == string::npos) {
        res = "./" + res;
    }
    return res;
#endif
}

// ─── Validar existencia y lectura de archivo ──────────────
bool validarArchivoLegible(const string& ruta, const string& descripcion, bool exigirNoVacio) {
    if (ruta.empty()) {
        cout << "[ERROR] Ruta no configurada para " << descripcion << "." << endl;
        return false;
    }
    error_code ec;
    if (!fs::exists(ruta, ec) || !fs::is_regular_file(ruta, ec)) {
        cout << "[ERROR] No existe o no es un archivo valido (" << descripcion << "): " << ruta << endl;
        return false;
    }
    ifstream f(ruta, ios::binary);
    if (!f.is_open()) {
        cout << "[ERROR] No se pudo abrir para lectura (" << descripcion << "): " << ruta << endl;
        return false;
    }
    if (exigirNoVacio) {
        f.seekg(0, ios::end);
        if (f.tellg() <= 0) {
            cout << "[ERROR] El archivo (" << descripcion << ") esta vacio: " << ruta << endl;
            return false;
        }
    }
    return true;
}

// ─── Asegurar carpeta padre de un archivo ─────────────────
bool asegurarDirectorioPadre(const string& rutaArchivo) {
    if (rutaArchivo.empty()) return false;
    error_code ec;
    fs::path p(rutaArchivo);
    if (p.has_parent_path()) {
        fs::path parent = p.parent_path();
        if (!parent.empty() && !fs::exists(parent, ec)) {
            return fs::create_directories(parent, ec);
        }
    }
    return true;
}

// ─── Tokenización y normalización UTF-8 compartida ────────
vector<string> normalizarTokensUTF8(const string& texto) {
    vector<string> tokens;
    string palabraActual;
    size_t i = 0;
    size_t n = texto.size();

    while (i < n) {
        unsigned char c = static_cast<unsigned char>(texto[i]);

        if (c < 128) {
            if (isalnum(c)) {
                palabraActual += static_cast<char>(tolower(c));
            } else if (!palabraActual.empty()) {
                tokens.push_back(palabraActual);
                palabraActual.clear();
            }
            i++;
        } else if (c == 0xC3 && i + 1 < n) {
            unsigned char c2 = static_cast<unsigned char>(texto[i + 1]);
            palabraActual += static_cast<char>(0xC3);
            if (c2 >= 0x80 && c2 <= 0x9F) {
                palabraActual += static_cast<char>(c2 + 0x20);
            } else {
                palabraActual += static_cast<char>(c2);
            }
            i += 2;
        } else {
            if (!palabraActual.empty()) {
                tokens.push_back(palabraActual);
                palabraActual.clear();
            }
            if ((c & 0xE0) == 0xC0) i += 2;
            else if ((c & 0xF0) == 0xE0) i += 3;
            else if ((c & 0xF8) == 0xF0) i += 4;
            else i++;
        }
    }

    if (!palabraActual.empty()) {
        tokens.push_back(palabraActual);
    }

    return tokens;
}

// ─── Timestamp actual YYYY-MM-DD HH:MM:SS ─────────────────
string obtenerTimestampActual() {
    auto ahora = chrono::system_clock::now();
    time_t tiempoT = chrono::system_clock::to_time_t(ahora);
    tm tmInfo{};
#ifdef _WIN32
    localtime_s(&tmInfo, &tiempoT);
#else
    localtime_r(&tiempoT, &tmInfo);
#endif
    stringstream ss;
    ss << put_time(&tmInfo, "%Y-%m-%d %H:%M:%S");
    return ss.str();
}
