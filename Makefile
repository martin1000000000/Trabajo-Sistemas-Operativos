# ─── Makefile SistOpe (Entrega 4 - Multiplataforma Windows / Linux WSL) ───
CXX      = g++
CXXFLAGS = -Wall -std=c++17 -Iinclude -pthread

ifeq ($(OS),Windows_NT)
    LDFLAGS = -lws2_32
    EXT     = .exe
else
    LDFLAGS =
    EXT     =
endif

# 1. Programa Principal SistOpe (con indice invertido paralelo y menu Entrega 4)
SRC_MAIN    = src/main.cpp src/utilidades.cpp src/usuarios.cpp src/perfiles.cpp src/indice.cpp
TARGET_MAIN = SistOpe$(EXT)

# 2. Subproceso Multiplicador de Matrices
SRC_MULTI    = src/multiplicador.cpp
TARGET_MULTI = multiplicador$(EXT)

# 3. Servidor de Juego Multiplayer (Sockets)
SRC_SERVER    = src/servidor_juego.cpp src/utilidades.cpp
TARGET_SERVER = servidor_juego$(EXT)

# 4. Cliente de Juego Multiplayer (Sockets)
SRC_CLIENT    = src/cliente_juego.cpp src/utilidades.cpp
TARGET_CLIENT = cliente_juego$(EXT)

# 5. Motor de Busqueda (Entrega 4 - Proceso 3)
SRC_MOTOR    = src/motor_busqueda.cpp src/utilidades.cpp
TARGET_MOTOR = motor_busqueda$(EXT)

# 6. Cache de Busqueda (Entrega 4 - Proceso 2)
SRC_CACHE    = src/cache.cpp src/utilidades.cpp
TARGET_CACHE = cache$(EXT)

# 7. Buscador SistOpe Interfaz (Entrega 4 - Proceso 1)
SRC_BUSCADOR    = src/buscador.cpp src/utilidades.cpp
TARGET_BUSCADOR = buscador$(EXT)

# 8. Generador Independiente de Indice Invertido (Entrega 4 - Rendimiento)
SRC_GEN_INDICE    = src/generador_indice.cpp src/indice.cpp src/utilidades.cpp
TARGET_GEN_INDICE = generador_indice$(EXT)

# 9. Coordinador de Rendimiento Paralelo (Entrega 4)
SRC_COORD    = src/coordinador_rendimiento.cpp src/utilidades.cpp
TARGET_COORD = coordinador_rendimiento$(EXT)

# Compilar todo
all: $(TARGET_MAIN) $(TARGET_MULTI) $(TARGET_SERVER) $(TARGET_CLIENT) \
     $(TARGET_MOTOR) $(TARGET_CACHE) $(TARGET_BUSCADOR) \
     $(TARGET_GEN_INDICE) $(TARGET_COORD)

$(TARGET_MAIN): $(SRC_MAIN)
	$(CXX) $(CXXFLAGS) $(SRC_MAIN) -o $(TARGET_MAIN) $(LDFLAGS)

$(TARGET_MULTI): $(SRC_MULTI)
	$(CXX) $(CXXFLAGS) $(SRC_MULTI) -o $(TARGET_MULTI)

$(TARGET_SERVER): $(SRC_SERVER)
	$(CXX) $(CXXFLAGS) $(SRC_SERVER) -o $(TARGET_SERVER) $(LDFLAGS)

$(TARGET_CLIENT): $(SRC_CLIENT)
	$(CXX) $(CXXFLAGS) $(SRC_CLIENT) -o $(TARGET_CLIENT) $(LDFLAGS)

$(TARGET_MOTOR): $(SRC_MOTOR)
	$(CXX) $(CXXFLAGS) $(SRC_MOTOR) -o $(TARGET_MOTOR) $(LDFLAGS)

$(TARGET_CACHE): $(SRC_CACHE)
	$(CXX) $(CXXFLAGS) $(SRC_CACHE) -o $(TARGET_CACHE) $(LDFLAGS)

$(TARGET_BUSCADOR): $(SRC_BUSCADOR)
	$(CXX) $(CXXFLAGS) $(SRC_BUSCADOR) -o $(TARGET_BUSCADOR) $(LDFLAGS)

$(TARGET_GEN_INDICE): $(SRC_GEN_INDICE)
	$(CXX) $(CXXFLAGS) $(SRC_GEN_INDICE) -o $(TARGET_GEN_INDICE) $(LDFLAGS)

$(TARGET_COORD): $(SRC_COORD)
	$(CXX) $(CXXFLAGS) $(SRC_COORD) -o $(TARGET_COORD) $(LDFLAGS)

# Compilar y ejecutar programa principal
run: $(TARGET_MAIN)
	./$(TARGET_MAIN) -u PorDefecto -p 123 -f A.TXT

# Limpiar ejecutables
ifeq ($(OS),Windows_NT)
clean:
	-cmd /c "del /Q /F SistOpe SistOpe.exe multiplicador multiplicador.exe servidor_juego servidor_juego.exe cliente_juego cliente_juego.exe motor_busqueda motor_busqueda.exe cache cache.exe buscador buscador.exe generador_indice generador_indice.exe coordinador_rendimiento coordinador_rendimiento.exe 2>nul"
else
clean:
	-rm -f SistOpe SistOpe.exe multiplicador multiplicador.exe servidor_juego servidor_juego.exe cliente_juego cliente_juego.exe motor_busqueda motor_busqueda.exe cache cache.exe buscador buscador.exe generador_indice generador_indice.exe coordinador_rendimiento coordinador_rendimiento.exe
endif

.PHONY: all run clean
