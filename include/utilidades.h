#ifndef UTILIDADES_H
#define UTILIDADES_H

#include <string>
#include <vector>
using namespace std;

// Lee el archivo .env y retorna el valor de una variable
string leerVariableEnv(const string& nombreVariable, bool silencioso = false);

// Valida que la entrada sea un número entero
int leerEntero(const string& mensaje);

// Valida que la entrada sea un número real (double)
double leerReal(const string& mensaje);

// Limpia la pantalla de consola (multiplataforma)
void limpiarPantalla();

// Pausa la consola hasta que el usuario presione Enter
void pausar();

// Función auxiliar para contar en un archivo
void conteoTexto(const string& filename);

// Verifica si un string es palíndromo
bool esPalindromo(const string& str);

// Obtiene variable desde getenv() o .env con valor por defecto opcional
string obtenerVariableEnvOConfig(const string& nombreVariable, const string& valorDefecto = "", bool silencioso = false);

// Obtiene el primer valor no vacío entre una lista de nombres (getenv primero, luego .env)
string obtenerVariableConFallback(const vector<string>& nombres, const string& valorDefecto = "");

// Valida si una variable de entorno es un entero válido en el rango [minimo, maximo]
bool validarVariableEntero(const string& nombreVariable, int& salida, int minimo = 1, int maximo = 1000000);

// Resuelve ruta de ejecutable multiplataforma (.exe en Windows, ./bin en Linux)
string resolverRutaEjecutable(const string& ruta);

// Valida que un archivo exista, sea regular y pueda leerse (opcionalmente no vacío)
bool validarArchivoLegible(const string& ruta, const string& descripcion, bool exigirNoVacio = true);

// Crea la carpeta padre de una ruta si no existe
bool asegurarDirectorioPadre(const string& rutaArchivo);

// Normaliza y tokeniza texto UTF-8 igual que el indexador (minúsculas alfanuméricas + UTF-8 Latin)
vector<string> normalizarTokensUTF8(const string& texto);

// Retorna timestamp actual en formato YYYY-MM-DD HH:MM:SS
string obtenerTimestampActual();

#endif // UTILIDADES_H
