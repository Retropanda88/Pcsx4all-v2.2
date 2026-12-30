/* Medidor de tiempo por parte del emulador.
   El port que no define perf_cambiar (SDL 1.2) compila igual y no mide nada. */
#ifndef PERF_H
#define PERF_H

enum { P_CPU, P_GPU, P_SPU, P_IMG, P_ESP, P_TOTAL };

/* cambia la parte que se esta midiendo y devuelve la anterior */
extern "C" int perf_cambiar(int parte) __attribute__((weak));

struct PerfScope {
	int antes;
	PerfScope(int p) : antes(perf_cambiar ? perf_cambiar(p) : 0) {}
	~PerfScope() { if (perf_cambiar) perf_cambiar(antes); }
};
#define PERF(p) PerfScope perf_scope_(p)

#endif
