# ==============================================================================
# Makefile para pcsx4all_sdl2 (SDL2 / C4droid - aarch64)
# ==============================================================================
# Uso rápido:
#   make          -> crea directorios obj2/ y compila $(TARGET)
#   make rebuild  -> limpia y recompila desde cero (ideal tras editar port.cpp)
#   make clean    -> elimina objetos intermedios y el binario
# ==============================================================================

# --- Salida y puerto de plataforma ---
TARGET = pcsx4all_android
PORT   = sdl2

# --- Plugins y núcleos seleccionables ---
# GPU: gpu_drhell es el predeterminado estable; si falla o quieres probar,
#      puedes cambiar a gpu_unai (recuerda hacer "make clean" al cambiar).
#GPU         = gpu_unai
#GPU         = gpu_drhell
GPU         = gpu_gles
SPU         = spu_franxis
INTERPRETER = interpreter_new
GTE         = gte_new

# --- Herramientas de compilación ---
CC  = gcc
CXX = g++
MD  = mkdir -p
RM  = rm -rf

# --- Rutas por defecto de BIOS y Memory Cards (escapadas para -D) ---
BIOS_FILE = \"scph1001.bin\"
MCD1_FILE = \"mcd001.mcr\"
MCD2_FILE = \"mcd002.mcr\"

# --- Ruta de librerías SDL2 en el toolchain de Android (C4droid) ---
SDL_LIB_DIR = /data/user/0/com.n0n3m4.droidc/files/gcc/aarch64-linux-android/lib

# --- Flags comunes de C y C++ ---
# -O2 / -ffast-math / -fomit-frame-pointer: optimización para ARM64.
# -fsigned-char: evita problemas de signo en buffers/audio/texto.
# -D$(GPU) / -D$(SPU) / -D$(INTERPRETER) / -D$(GTE): activan el plugin elegido.
# -DXA_HACK / -DNO_MEM_HACKS: compatibilidad en builds móviles.
CFLAGS = -O2 -ffast-math -fomit-frame-pointer -fsigned-char \
	-Wall -Wno-sign-compare -Wunused -Wpointer-arith \
	-Isrc -Isrc/zlib -Isrc/spu/$(SPU) -D$(SPU) \
	-Isrc/gpu/$(GPU) -D$(GPU) -D$(INTERPRETER) -D$(GTE) \
	-Isrc/port/$(PORT) -Isrc/gte/$(GTE) \
	-DXA_HACK -DBIOS_FILE=$(BIOS_FILE) -DMCD1_FILE=$(MCD1_FILE) -DMCD2_FILE=$(MCD2_FILE) \
	-DINLINE="static inline" -DNO_MEM_HACKS \
	-Dwiz_malloc=malloc -Dwiz_free=free

# Flags exclusivos de C++: sin RTTI, permisivo con código legacy y narrowing.
CXXFLAGS = $(CFLAGS) -fno-rtti -fpermissive -Wno-narrowing

# --- Enlazado (orden importa: SDL2main antes de SDL2, math y zlib al final) ---
LDFLAGS = -L$(SDL_LIB_DIR) -lSDL2main -lSDL2 -lm -lz

# --- Compilación guiada por perfil (PGO) ---
#   PGO = 0  normal
#   PGO = 1  entrenar: juega unos minutos y vuelve a la lista de juegos;
#            la app se cierra sola y deja los datos en perfil/
#   PGO = 2  usar esos datos para optimizar
# Al cambiar este número se recompila todo solo (basta con darle a Run).
PGO = 0
PGO_DIR = $(CURDIR)/perfil
ifeq ($(PGO),1)
CFLAGS  += -fprofile-generate=$(PGO_DIR) -DPGO_ENTRENAR
LDFLAGS += -fprofile-generate=$(PGO_DIR)
endif
ifeq ($(PGO),2)
CFLAGS  += -fprofile-use=$(PGO_DIR)
endif

# --- Árbol de carpetas para objetos (.o) espejo de src/ ---
OBJDIRS = \
	obj2 obj2/gpu obj2/gpu/$(GPU) \
	obj2/spu obj2/spu/$(SPU) \
	obj2/interpreter obj2/interpreter/$(INTERPRETER) \
	obj2/zlib obj2/port obj2/port/$(PORT) \
	obj2/gte obj2/gte/$(GTE)

# --- Objetos compilados que forman el ejecutable ---
OBJS = \
	obj2/r3000a.o obj2/misc.o obj2/plugins.o obj2/psxmem.o obj2/psxhw.o \
	obj2/psxcounters.o obj2/psxdma.o obj2/psxbios.o obj2/psxhle.o \
	obj2/interpreter/$(INTERPRETER)/psxinterpreter.o \
	obj2/gte/$(GTE)/gte.o obj2/mdec.o obj2/decode_xa.o obj2/cdriso.o \
	obj2/cdrom.o obj2/sio.o obj2/pad.o \
	obj2/gpu/$(GPU)/gpu.o \
	obj2/spu/$(SPU)/spu.o \
	obj2/zlib/adler32.o obj2/zlib/compress.o obj2/zlib/crc32.o obj2/zlib/gzio.o \
	obj2/zlib/uncompr.o obj2/zlib/deflate.o obj2/zlib/trees.o obj2/zlib/zutil.o \
	obj2/zlib/inflate.o obj2/zlib/infblock.o obj2/zlib/infcodes.o obj2/zlib/inftrees.o \
	obj2/zlib/inffast.o obj2/zlib/infutil.o \
	obj2/port/$(PORT)/port.o \
	obj2/port/$(PORT)/frontend.o \
	obj2/profiler.o obj2/debug.o

# Variables del emulador en secciones propias, para reiniciarlas entre juegos.
# Se hace con el enlazador (ld), porque C4droid no trae objcopy.
EMU_LD = $(shell $(CXX) -print-prog-name=ld)
EMU_OBJS = $(filter-out obj2/port/% obj2/zlib/%,$(OBJS))
EMU_SCRIPT = SECTIONS { emu_data 0 : { *(.data .data.rel .data.rel.local) } emu_bss 0 : { *(.bss) *(COMMON) } }

.PHONY: all maketree rebuild clean

# Objetivo por defecto
all: maketree $(TARGET)

# Si cambia el Makefile (por ejemplo PGO) se vuelve a compilar todo
$(OBJS): Makefile

# Enlazado final del binario
$(TARGET): $(OBJS)
	@echo '$(EMU_SCRIPT)' > obj2/emu.ld
	$(EMU_LD) -r -T obj2/emu.ld $(EMU_OBJS) -o obj2/emu.o
	$(CXX) obj2/emu.o $(filter-out $(EMU_OBJS),$(OBJS)) $(LDFLAGS) -o $@

obj2/%.o: src/%.c
	@echo Compiling $<...
	$(CC) $(CFLAGS) -c $< -o $@

obj2/%.o: src/%.cpp
	@echo Compiling $<...
	$(CXX) $(CXXFLAGS) -c $< -o $@

# Crea la estructura de carpetas en obj2/ sin duplicados
$(sort $(OBJDIRS)):
	$(MD) $@

maketree: $(sort $(OBJDIRS))

# Recompilación limpia (evita mezclar .o si cambias GPU/SPU o macros)
rebuild: clean all

# Limpieza de artefactos de compilación
clean:
	$(RM) obj2 $(TARGET)
