#include <iostream>
#include <string>
#include <cstring>
#include <cstdlib>
#include <fstream>
#include <cctype>
#include "estructuras.h"
#include "utilidades.h"
#include "usuarios.h"
#include "perfiles.h"
#include "indice.h"

using namespace std;

int main(int argc, char* argv[]) {
    string argUser = "";
    string argPass = "";
    string argFile = "";

    // Parsear argumentos
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-u") == 0 && i + 1 < argc) {
            argUser = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "-p") == 0 && i + 1 < argc) {
            argPass = argv[i + 1];
            i++;
        } else if (strcmp(argv[i], "-f") == 0 && i + 1 < argc) {
            argFile = argv[i + 1];
            i++;
        }
    }

    if (argUser.empty() || argPass.empty() || argFile.empty()) {
        cout << "[ERROR] Faltan argumentos. Uso: ./SistOpe -u <user> -p <pass> -f <file>" << endl;
        return 1;
    }

    // ─── 1. Leer variables de entorno desde .env ──────────
    string archivoUsuarios = leerVariableEnv("USER_FILE");
    string archivoPerfiles = leerVariableEnv("PERFIL_FILE");
    string multiplicadorExe = leerVariableEnv("MULTIPLICADOR_EXE");

    // Asumir .DAT porque usamos modo binario
    if (archivoUsuarios.empty()) archivoUsuarios = "USUARIOS.DAT";
    if (archivoPerfiles.empty()) archivoPerfiles = "PERFILES.DAT";
    if (multiplicadorExe.empty()) multiplicadorExe = "multiplicador.exe";

#ifndef _WIN32
    if (multiplicadorExe.size() > 4 && multiplicadorExe.substr(multiplicadorExe.size() - 4) == ".exe") {
        multiplicadorExe = multiplicadorExe.substr(0, multiplicadorExe.size() - 4);
    }
    if (multiplicadorExe.find('/') == string::npos) {
        multiplicadorExe = "./" + multiplicadorExe;
    }
#endif

    // ─── 2. Cargar datos desde archivos a memoria ─────────
    ListaUsuarios listaUsuarios;
    cargarUsuariosDesdeArchivo(listaUsuarios, archivoUsuarios);

    ListaPerfiles listaPerfiles;
    cargarPerfilesDesdeArchivo(listaPerfiles, archivoPerfiles);

    // ─── 3. Autenticación ─────────────────────────────────
    bool validLogin = false;
    string loggedProfile = "";
    string loggedName = "";

    for (size_t i = 0; i < listaUsuarios.usuarios.size(); i++) {
        if (argUser == listaUsuarios.usuarios[i].username && argPass == listaUsuarios.usuarios[i].password) {
            validLogin = true;
            loggedProfile = listaUsuarios.usuarios[i].perfil;
            loggedName = listaUsuarios.usuarios[i].nombre;
            break;
        }
    }

    // Descomentar las siguientes lineas para forzar el ingreso como ADMIN
    // en caso de que la base de datos (archivos .DAT) haya sido eliminada:
    // validLogin = true;
    // loggedProfile = "ADMIN";
    // loggedName = "Admin_Default";

    // Comentar estas lineas para probar rapidamente si no tienes base de datos cargada:
    if (!validLogin) {
        cout << "[ERROR] Credenciales invalidas para el usuario '" << argUser << "'." << endl;
        return 1;
        
    }

    // Cargar permisos del perfil
    int allowedOptions[20];
    int numAllowedOptions = 0;
    for (size_t i = 0; i < listaPerfiles.perfiles.size(); i++) {
        if (strcmp(listaPerfiles.perfiles[i].nombre, loggedProfile.c_str()) == 0) {
            numAllowedOptions = listaPerfiles.perfiles[i].num_opciones;
            for (int j = 0; j < numAllowedOptions; j++) {
                allowedOptions[j] = listaPerfiles.perfiles[i].opciones[j];
            }
            break;
        }
    }

    // ─── 4. Menú principal ────────────────────────────────
    int opcion;
    do {
        limpiarPantalla();
        cout << "===================================" << endl;
        cout << "          MENU PRINCIPAL" << endl;
        cout << "  Usuario: " << loggedName << " | Perfil: " << loggedProfile << endl;
        cout << "===================================" << endl;
        cout << "  1) Admin de usuarios y perfiles" << endl;
        cout << "  2) Multiplica matrices NxM" << endl;
        cout << "  3) Juego" << endl;
        cout << "  4) Es palindromo?" << endl;
        cout << "  5) Calcular f(x) = x*x + 2x + 8" << endl;
        cout << "  6) Conteo texto (usar archivo de consola -f)" << endl;
        cout << "  7) Conteo texto (ingresar nueva ruta)" << endl;
        cout << "  8) Crear indice invertido" << endl;
        cout << "  9) Buscador SistOpe" << endl;
        cout << " 10) Analisis de rendimiento del indice invertido" << endl;
        cout << " 11) Estadisticas del juego multiplayer" << endl;
        cout << "  0) Salir" << endl;
        cout << "===================================" << endl;

        opcion = leerEntero("Opcion: ");

        // Verificar permisos
        bool hasPermission = false;
        if (opcion == 0) {
            hasPermission = true;
        } else if (opcion == 1) {
            hasPermission = (loggedProfile == "ADMIN"); // Opcion 1 exclusiva para perfil ADMIN
        } else if (loggedProfile == "ADMIN") {
            hasPermission = true; // Perfil ADMIN tiene acceso a todas las opciones del sistema
        } else {
            for (int i = 0; i < numAllowedOptions; i++) {
                if (allowedOptions[i] == opcion) {
                    hasPermission = true;
                    break;
                }
            }
        }

        if (!hasPermission && opcion != 0) {
            if (opcion == 1) {
                cout << "[ACCESO DENEGADO] Solo disponible para perfil ADMIN." << endl;
            } else {
                cout << "[ACCESO DENEGADO] Tu perfil " << loggedProfile << " no tiene permiso para la opcion " << opcion << "." << endl;
            }
            pausar();
            continue; // Volver al inicio del bucle
        }

        switch (opcion) {
            case 1: {
                int subOpt;
                do {
                    limpiarPantalla();
                    cout << "--- ADMINISTRACION DE USUARIOS Y PERFILES ---" << endl;
                    cout << "1) Gestion de Usuarios" << endl;
                    cout << "2) Gestion de Perfiles" << endl;
                    cout << "0) Volver" << endl;
                    subOpt = leerEntero("Opcion: ");
                    if (subOpt == 1) menuUsuarios(listaUsuarios, archivoUsuarios, listaPerfiles);
                    else if (subOpt == 2) menuPerfiles(listaPerfiles, archivoPerfiles);
                } while (subOpt != 0);
                break;
            }
            case 2: {
                string rutaA, rutaB, sep;
                cout << "Ingrese ruta matriz A: ";
                getline(cin, rutaA);
                cout << "Ingrese ruta matriz B: ";
                getline(cin, rutaB);
                cout << "Ingrese separador (ej. '#'): ";
                getline(cin, sep);
                
                string cmd = multiplicadorExe + " \"" + rutaA + "\" \"" + rutaB + "\" \"" + sep + "\" \"" + loggedName + "\" \"" + loggedProfile + "\"";
                cout << "Ejecutando: " << cmd << endl;
                system(cmd.c_str());
                pausar();
                break;
            }
            case 3: {
                cout << "\n===================================" << endl;
                cout << "  JUEGO MULTIPLAYER MEDIANTE SOCKETS" << endl;
                cout << "===================================" << endl;
                cout << "  1) Conectar como Jugador (Lanzar Cliente)" << endl;
                cout << "  2) Iniciar Servidor de Juego" << endl;
                cout << "  0) Volver al menu" << endl;
                int optJuego = leerEntero("Opcion: ");
                if (optJuego == 1) {
#ifdef _WIN32
                    string cmd = "cliente_juego.exe \"" + loggedName + "\"";
#else
                    string cmd = "./cliente_juego \"" + loggedName + "\"";
#endif
                    system(cmd.c_str());
                } else if (optJuego == 2) {
#ifdef _WIN32
                    cout << "[INFO] Iniciando servidor de juego en nueva ventana..." << endl;
                    system("taskkill /F /IM servidor_juego.exe >nul 2>&1 & start servidor_juego.exe");
#else
                    cout << "[INFO] Iniciando servidor de juego en segundo plano..." << endl;
                    system("pkill -x servidor_juego >/dev/null 2>&1; nohup ./servidor_juego >/dev/null 2>&1 &");
                    system("sleep 1");
                    cout << "[OK] Servidor de juego activo en el puerto 8080." << endl;
#endif
                }
                pausar();
                break;
            }
            case 4: {
                cout << "1) Validar  2) Cancelar" << endl;
                int optPal = leerEntero("Opcion: ");
                if (optPal == 1) {
                    string text;
                    cout << "Ingrese texto a validar: ";
                    getline(cin, text);
                    if (esPalindromo(text)) cout << "Es palindromo!" << endl;
                    else cout << "NO es palindromo." << endl;
                }
                pausar();
                break;
            }
            case 5: {
                int optF;
                do {
                    limpiarPantalla();
                    cout << "===================================" << endl;
                    cout << "  Calcular f(x) = x*x + 2x + 8" << endl;
                    cout << "===================================" << endl;
                    cout << "  1) Ingresar X y calcular" << endl;
                    cout << "  0) VOLVER" << endl;
                    cout << "===================================" << endl;
                    optF = leerEntero("Opcion: ");
                    if (optF == 1) {
                        double x = leerReal("Ingrese el valor de X: ");
                        double res = (x * x) + (2 * x) + 8;
                        cout << "f(" << x << ") = " << res << endl;
                        pausar();
                    }
                } while (optF != 0);
                break;
            }
            case 6: {
                cout << "Conteo sobre archivo de parametro: " << argFile << endl;
                conteoTexto(argFile);
                int volver;
                do {
                    volver = leerEntero("[0] VOLVER: ");
                } while (volver != 0);
                break;
            }
            case 7: {
                string path;
                cout << "Ingrese path del archivo: ";
                getline(cin, path);
                conteoTexto(path);
                int volver;
                do {
                    volver = leerEntero("[0] VOLVER: ");
                } while (volver != 0);
                break;
            }
            case 8: {
                crearIndiceInvertidoParalelo();
                pausar();
                break;
            }
            case 9: {
                string rutaIndice = obtenerVariableConFallback({"PATH_INDICE_INVERTIDO", "INDICE_FILE"});
                string rutaMapa = obtenerVariableConFallback({"PATH_MAPA_LIBROS", "MAPA_LIBROS_FILE"});
                string pathBuscador = obtenerVariableEnvOConfig("PATH_BUSCADOR", "", true);

                if (pathBuscador.empty()) {
                    cout << "[ERROR] La variable de entorno PATH_BUSCADOR no esta definida." << endl;
                } else if (!validarArchivoLegible(rutaIndice, "Indice invertido") ||
                           !validarArchivoLegible(rutaMapa, "Mapa de libros")) {
                    cout << "[INFO] Ejecute primero la opcion 8 para generar el indice invertido y mapa de libros." << endl;
                } else {
                    string exeBuscador = resolverRutaEjecutable(pathBuscador);
                    if (validarArchivoLegible(exeBuscador, "Programa buscador")) {
                        string cmd = "\"" + exeBuscador + "\"";
                        system(cmd.c_str());
                    }
                }
                pausar();
                break;
            }
            case 10: {
                string pathCoord = obtenerVariableEnvOConfig("PATH_ANALISIS_RENDIMIENTO", "", true);
                if (pathCoord.empty()) {
                    cout << "[ERROR] La variable de entorno PATH_ANALISIS_RENDIMIENTO no esta definida." << endl;
                } else {
                    string exeCoord = resolverRutaEjecutable(pathCoord);
                    if (validarArchivoLegible(exeCoord, "Coordinador de rendimiento")) {
                        string cmd = "\"" + exeCoord + "\"";
                        system(cmd.c_str());
                    }
                }
                pausar();
                break;
            }
            case 11: {
                string rutaLogJuego = obtenerVariableConFallback({"PATH_LOG_JUEGO", "GAME_LOG"});
                string scriptStats = obtenerVariableEnvOConfig("PATH_PYTHON_ESTADISTICAS", "", true);
                string pythonCmd = obtenerVariableEnvOConfig("PYTHON_CMD", "python", true);

                if (scriptStats.empty()) {
                    cout << "[ERROR] La variable de entorno PATH_PYTHON_ESTADISTICAS no esta definida." << endl;
                } else if (validarArchivoLegible(rutaLogJuego, "Log del juego multiplayer") &&
                           validarArchivoLegible(scriptStats, "Script Python de estadisticas", false)) {
                    string cmd = pythonCmd + " \"" + scriptStats + "\"";
                    system(cmd.c_str());
                }
                pausar();
                break;
            }
            case 0:
                cout << endl << "Saliendo del sistema... Hasta luego!" << endl;
                break;
            default:
                cout << "[ERROR] Opcion no valida." << endl;
                pausar();
                break;
        }
    } while (opcion != 0);

    return 0;
}
