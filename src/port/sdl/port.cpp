#include "port.h"
#include "r3000a.h"
#include "plugins.h"
#include "profiler.h"
#include <SDL/SDL.h>
#include <cstring>
#include <cstdio>
#include <stdint.h>
#include <setjmp.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <fcntl.h>

enum {
	DKEY_SELECT = 0,
	DKEY_L3,
	DKEY_R3,
	DKEY_START,
	DKEY_UP,
	DKEY_RIGHT,
	DKEY_DOWN,
	DKEY_LEFT,
	DKEY_L2,
	DKEY_R2,
	DKEY_L1,
	DKEY_R1,
	DKEY_TRIANGLE,
	DKEY_CIRCLE,
	DKEY_CROSS,
	DKEY_SQUARE,

	DKEY_TOTAL
};

int 			KEY_UP			=		SDLK_UP,
			KEY_DOWN		=		SDLK_DOWN,
			KEY_LEFT		=		SDLK_LEFT,
			KEY_RIGHT		=		SDLK_RIGHT,
			
			KEY_SQUARE		=		SDLK_c,
			KEY_CIRCLE		=		SDLK_b,
			KEY_TRIANGLE		=		SDLK_d,
			KEY_CROSS		=		SDLK_a,

			KEY_START		=		SDLK_RETURN,
			KEY_SELECT		=		SDLK_F11,
			KEY_L1			=		SDLK_e,
			KEY_L2			=		SDLK_7,
			KEY_R1			=		SDLK_f,
			KEY_R2			=		SDLK_8,
			
			KEY_SAVE		=		SDLK_ASTERISK,
			KEY_LOAD		=		SDLK_HASH,
			KEY_SHOWFPS		=		SDLK_0;


int SOUND_BUFFER_SIZE = 1024;
int audio_volume = 100;              /* 0-100, se cambia en el menu */
SDL_Surface	*screen=NULL;
unsigned short *SCREEN=NULL;

void DrawString(char *c,int column,Uint16 color);

#ifdef DEBUG_FAST_MEMORY
unsigned long long totalreads=0;
unsigned long long totalreads_ok=0;
unsigned long long totalreads_hw=0;
unsigned long long totalreads_mh=0;
unsigned long long totalwrites=0;
unsigned long long totalwrites_ok=0;
unsigned long long totalwrites_hw=0;
unsigned long long totalwrites_mh=0;
#endif
#ifdef DEBUG_IO_CYCLE_COUNTER
unsigned iocycle_saltado=0;
unsigned iocycle_ok=0;
#endif
void pcsx4all_exit(void)
{
	if(SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
#ifdef DEBUG_FAST_MEMORY
	printf("READS TOTAL = %iK, OK=%iK (%.2f%%), HW=%iK (%.2f%%), MH=%iK (%.2f%%)\n",(unsigned)(totalreads/1000LL),(unsigned)(totalreads_ok/1000LL),(((double)totalreads_ok)*100.0)/((double)totalreads),(unsigned)(totalreads_hw/1000LL),(((double)totalreads_hw)*100.0)/((double)totalreads),(unsigned)(totalreads_mh/1000LL),(((double)totalreads_mh)*100.0)/((double)totalreads));
	printf("WRITES TOTAL = %iK, OK=%iK (%.2f%%), HW=%iK (%.2f%%), MH=%iK (%.2f%%)\n",(unsigned)(totalwrites/1000LL),(unsigned)(totalwrites_ok/1000LL),(((double)totalwrites_ok)*100.0)/((double)totalwrites),(unsigned)(totalwrites_hw/1000LL),(((double)totalwrites_hw)*100.0)/((double)totalwrites),(unsigned)(totalwrites_mh/1000LL),(((double)totalwrites_mh)*100.0)/((double)totalwrites));
#endif
#ifdef DEBUG_IO_CYCLE_COUNTER
	printf("IOCYCLE: %i/%i (%.2f%%)\n",iocycle_ok+iocycle_saltado,iocycle_ok, (((double)iocycle_ok)*100.0)/((double)(iocycle_ok+iocycle_saltado)));
#endif
	pcsx4all_prof_show();
	dbg_print_analysis();
	ReleasePlugins();
	psxShutdown();
	SDL_Quit();
	exit(0);
}

static unsigned short pad1=0xffff;
static unsigned short pad2=0xffff;

char fpstext[24];
#ifdef gpu_unai
extern bool show_fps;
#else
bool show_fps;
#endif
static int autosavestate=0;
static int grabar=0;               /* la tecla 9 graba 30 s en spu.wav */
static volatile unsigned cortes=0; /* veces que el anillo se quedo vacio */

static jmp_buf volver_lista;        /* para salir del juego sin cerrar */
extern int frontend_pause(void);

static void video_juego(void)
{
	screen = SDL_SetVideoMode(320, 240, 16, SDL_HWSURFACE);
	if(screen == NULL) { puts("NO Set VideoMode 320x240x16"); exit(0); }
	if(SDL_MUSTLOCK(screen)) SDL_LockSurface(screen);
	SCREEN=(unsigned short*)screen->pixels;
}

/* pausa el juego y abre las opciones */
static void abrir_menu(void)
{
	SDL_PauseAudio(1);
	if(SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
	int seguir = frontend_pause();
	video_juego();
	pad1 = pad2 = 0xffff;       /* las teclas soltadas en el menu */
	SDL_PauseAudio(0);
	if (!seguir) longjmp(volver_lista, 1);
}

void pad_update(void){
	int menu = 0;
	SDL_Event event;
	int key = 0;
	while(SDL_PollEvent(&event)){
		key = event.key.keysym.sym;
		switch(event.type){
			case SDL_QUIT:
				if (autosavestate) {	
					toExit=1;
					toSaveState=1;
				}else
				pcsx4all_exit();
				break;
			case SDL_KEYDOWN:
				if (key == KEY_UP)			pad1 &= ~(1 << DKEY_UP);
				if (key == KEY_DOWN)		pad1 &= ~(1 << DKEY_DOWN);
				if (key == KEY_LEFT)		pad1 &= ~(1 << DKEY_LEFT);
				if (key == KEY_RIGHT)		pad1 &= ~(1 << DKEY_RIGHT);

				if (key == KEY_SQUARE)		pad1 &= ~(1 << DKEY_SQUARE);
				if (key == KEY_CIRCLE)		pad1 &= ~(1 << DKEY_CIRCLE);
				if (key == KEY_TRIANGLE)	pad1 &= ~(1 << DKEY_TRIANGLE);
				if (key == KEY_CROSS)		pad1 &= ~(1 << DKEY_CROSS);

				if (key == KEY_L1)			pad1 &= ~(1 << DKEY_L1);
				if (key == KEY_L2)			pad1 &= ~(1 << DKEY_L2);
				if (key == KEY_R1)			pad1 &= ~(1 << DKEY_R1);
				if (key == KEY_R2)			pad1 &= ~(1 << DKEY_R2);

				if (key == KEY_START)		pad1 &= ~(1 << DKEY_START);
				if (key == KEY_SELECT)		pad1 &= ~(1 << DKEY_SELECT);
			
				if (key == KEY_SHOWFPS)		show_fps=!show_fps;
				if (key == SDLK_9)		grabar=1;

				if (key == KEY_LOAD)	 	if ((!toLoadState)&&(!toSaveState)) 	toLoadState=1;
				if (key == KEY_SAVE)	 	if ((!toLoadState)&&(!toSaveState))		toSaveState=1;

				/* boton atras, o SELECT + START a la vez */
				if (key == SDLK_ESCAPE || key == SDLK_BACKSPACE)	menu=1;
				if (!(pad1 & (1 << DKEY_SELECT)) && !(pad1 & (1 << DKEY_START)))	menu=1;
				break;
			
			case SDL_KEYUP:
				if (key == KEY_UP)			pad1 |= (1 << DKEY_UP);
				if (key == KEY_DOWN)		pad1 |= (1 << DKEY_DOWN);
				if (key == KEY_LEFT)		pad1 |= (1 << DKEY_LEFT);
				if (key == KEY_RIGHT)		pad1 |= (1 << DKEY_RIGHT);

				if (key == KEY_SQUARE)		pad1 |= (1 << DKEY_SQUARE);
				if (key == KEY_CIRCLE)		pad1 |= (1 << DKEY_CIRCLE);
				if (key == KEY_TRIANGLE)	pad1 |= (1 << DKEY_TRIANGLE);
				if (key == KEY_CROSS)		pad1 |= (1 << DKEY_CROSS);

				if (key == KEY_L1)			pad1 |= (1 << DKEY_L1);
				if (key == KEY_L2)			pad1 |= (1 << DKEY_L2);
				if (key == KEY_R1)			pad1 |= (1 << DKEY_R1);
				if (key == KEY_R2)			pad1 |= (1 << DKEY_R2);

				if (key == KEY_START)		pad1 |= (1 << DKEY_START);
				if (key == KEY_SELECT)		pad1 |= (1 << DKEY_SELECT);
				break;
				
			default: break;
			}
		}
		if (menu) abrir_menu();
	}

unsigned short pad_read(int num)
{
	if (num==0) return pad1; else return pad2;
}

/* ---------- Audio: anillo de muestras s16 mono con velocidad adaptable ---------- */

#define RB_SIZE    16384u            /* muestras, potencia de 2 */
#define RB_MASK    (RB_SIZE - 1u)
#define RB_MAXIMO  10240u            /* tope del objetivo (~464 ms) */
#define RB_FRENO   3932u             /* frenado maximo: 6% en 16.16 */

static short *sound_buffer = NULL;
static volatile unsigned rb_w = 0, rb_r = 0;
static unsigned rb_frac = 0;         /* posicion entre dos muestras, 16 bits */
static int sound_initted = 0;
/* muestras que se intenta tener guardadas; empieza en ~278 ms y sube si hay cortes */
static volatile unsigned rb_objetivo = 5120u;
static volatile unsigned rafaga_max = 0; /* muestras que SDL pide de golpe */
static volatile int sound_running = 0;

static void sound_mix(void *unused, Uint8 *stream, int len) {
	(void)unused;
	short *out = (short *)stream;
	unsigned n = (unsigned)len / 2u, i = 0;

	static Uint32 ultimo = 0;
	static unsigned rafaga = 0, llamadas = 0;
	Uint32 t = SDL_GetTicks();
	rafaga = (t - ultimo < 5u) ? rafaga + n : n;
	ultimo = t;
	if (++llamadas > 200u && rafaga > rafaga_max) rafaga_max = rafaga;

	if (sound_running && sound_buffer) {
		unsigned r = rb_r, avail = rb_w - r, step = 65536u;

		unsigned obj = rb_objetivo;
		if (avail < obj)
			step -= RB_FRENO * (obj - avail) / obj;

		for (; i < n && rb_w - r >= 2u; i++) {
			int a = sound_buffer[r & RB_MASK];
			int b = sound_buffer[(r + 1u) & RB_MASK];
			out[i] = (short)(a + (((b - a) * (int)(rb_frac >> 1)) >> 15));
			rb_frac += step;
			r += rb_frac >> 16;
			rb_frac &= 0xffffu;
		}
		rb_r = r;
		if (i < n) { cortes++; sound_running = 0; }
	}
	for (; i < n; i++) out[i] = 0;
}

void sound_init(void) {
#ifndef spu_null
	if (sound_initted) return;
	sound_initted = 1;

	SDL_AudioSpec fmt;
	SDL_AudioSpec obt;
	memset(&fmt, 0, sizeof(fmt));
	memset(&obt, 0, sizeof(obt));

	fmt.format = AUDIO_S16;
	fmt.channels = 1;
#ifdef spu_franxis
	fmt.freq = 22050;
	fmt.samples = 768;
#else
	fmt.freq = 44100;
	fmt.samples = 768;
#endif
	fmt.callback = sound_mix;
	fmt.userdata = NULL;

	rb_w = rb_r = rb_frac = 0;
	sound_running = 0;

	if (!sound_buffer)
		sound_buffer = (short *)calloc(RB_SIZE, sizeof(short));

	if (SDL_OpenAudio(&fmt, &obt) < 0) {
		sound_initted = 0;
		return;
	}
	printf("[SDL_AUDIO] req freq=%d samples=%d | obt freq=%d samples=%d ch=%d\n",
	       fmt.freq, fmt.samples, obt.freq, obt.samples, obt.channels);
	SDL_PauseAudio(0);
#endif
}

void sound_close(void) {
#ifndef spu_null
	sound_running = 0;
	if (!sound_initted) return;
	sound_initted = 0;

	SDL_PauseAudio(1);
	SDL_CloseAudio();

	SDL_LockAudio();
	if (sound_buffer) {
		free(sound_buffer);
		sound_buffer = NULL;
	}
	rb_w = rb_r = rb_frac = 0;
	SDL_UnlockAudio();
#endif
}

unsigned long sound_get(void) {
#ifndef spu_null
	if (!sound_initted || !sound_buffer) return 24193;
	return 0; /* el freno vive en sound_set() */
#else
	return 24193;
#endif
}

/* 30 s de la salida del SPU (s16 mono 22050 Hz), antes del anillo */
static void volcar_wav(const unsigned char *p, long n)
{
	static FILE *f = NULL;
	static long quedan = 22050L * 2 * 30;
	static const unsigned char cab[44] = {
		'R','I','F','F', 0x1C,0x30,0x14,0, 'W','A','V','E',
		'f','m','t',' ', 16,0,0,0, 1,0, 1,0,
		0x22,0x56,0,0, 0x44,0xAC,0,0, 2,0, 16,0,
		'd','a','t','a', 0xF8,0x2F,0x14,0
	};

	if (!grabar || quedan <= 0) return;
	if (!f) {
		f = fopen("spu.wav", "wb");
		if (!f) { quedan = 0; return; }
		fwrite(cab, 1, sizeof(cab), f);
	}
	if (n > quedan) n = quedan;
	fwrite(p, 1, (size_t)n, f);
	quedan -= n;
	if (quedan == 0) { fclose(f); f = NULL; }
}

/* Diagnostico del ultimo corte: peor pausa del emulador y su velocidad */
static unsigned corte_pausa = 0, corte_vel = 0;
static Uint32 fin_anterior = 0;

static void medir_pausa(void)
{
	static Uint32 t0 = 0;
	static u32 c0 = 0;
	static unsigned actual = 0, previa = 0, vel = 100, vistos = 0;
	Uint32 ahora = SDL_GetTicks();

	/* tiempo que el emulador tardo en producir este bloque (~26 ms) */
	if (fin_anterior && ahora - fin_anterior > actual) actual = ahora - fin_anterior;

	if (cortes != vistos) {
		vistos = cortes;
		corte_pausa = actual > previa ? actual : previa;
		corte_vel = vel;
		/* si no fue una pausa larga (una carga), faltaba colchon */
		if (corte_pausa < 100u && rb_objetivo < RB_MAXIMO) rb_objetivo += 1024u;
	}
	if (!t0) { t0 = ahora; c0 = psxRegs.cycle; return; }
	if (ahora - t0 >= 1000u) {
		u32 dc = psxRegs.cycle - c0;
		vel = (unsigned)((double)dc * 100000.0 / (33868800.0 * (ahora - t0)) + 0.5);
		previa = actual;
		actual = 0;
		t0 = ahora;
		c0 = psxRegs.cycle;
	}
}

void sound_set(unsigned char* pSound, long lBytes) {
#ifndef spu_null
	if (!sound_initted || !sound_buffer || !pSound || lBytes < 4) return;
	if (lBytes > 65536) return;

	medir_pausa();
	volcar_wav(pSound, lBytes);

	const short *src = (const short *)pSound;
	unsigned count = (unsigned)(lBytes / 2);

	SDL_LockAudio();
	unsigned w = rb_w;
	if (w - rb_r + count <= RB_SIZE) {
		int gain = audio_volume * 256 / 100;
		for (unsigned i = 0; i < count; i++)
			sound_buffer[(w + i) & RB_MASK] = (short)((src[i] * gain) >> 8);
		rb_w = w + count;
	}
	if (!sound_running && rb_w - rb_r >= rb_objetivo - 1024u) sound_running = 1;
	SDL_UnlockAudio();

	/* el audio marca el ritmo: esperar mientras sobre */
	for (unsigned t = 0; sound_running && rb_w - rb_r > rb_objetivo && t < 200u; t++)
		SDL_Delay(1);
	fin_anterior = SDL_GetTicks();
#endif
}

/* Limitador de respaldo: solo se usa cuando el audio no esta marcando el ritmo */
static void Fps_sincronizar(u32 frame_ms)
{
	static u32 last_time = 0;
	
	if (last_time == 0) {
		last_time = SDL_GetTicks();
		return;
	}

	while ((SDL_GetTicks() - last_time) < frame_ms) 
	{
		SDL_Delay(1); 
	}

	last_time += frame_ms;

	if ((SDL_GetTicks() - last_time) > frame_ms) {
		last_time = SDL_GetTicks();
	}
}

/* Cuenta los cuadros mostrados y actualiza el texto una vez por segundo */
extern int spu_franxis_ver; /* definida en spu.cpp nuevo */
static char fps_overlay[64] = "FPS: --";

static void fps_contar(void)
{
	static Uint32 inicio = 0;
	static unsigned cuadros = 0;
	Uint32 ahora = SDL_GetTicks();

	if (inicio == 0) inicio = ahora;
	cuadros++;

	if (ahora - inicio >= 1000u) {
		unsigned fps = (unsigned)((cuadros * 1000u) / (ahora - inicio));
		snprintf(fps_overlay, sizeof(fps_overlay), "FPS:%u ", fps);
		cuadros = 0;
		inicio = ahora;
	}
}

void video_flip(void)
{
	fps_contar();
	if (show_fps) DrawString(fps_overlay,0,0);

	SDL_Flip(screen);

	if (!sound_running) Fps_sincronizar(Config.PsxType ? 20u : 16u);
}

void video_set(unsigned short* pVideo,unsigned int width,unsigned int height)
{
	int y;
	unsigned short *ptr=(unsigned short *)SCREEN;
	int w=(width>320?320:width);
	int h=(height>240?240:height);
	for (y=0;y<h;y++)
	{
		memcpy (ptr,pVideo,w*2);
		ptr+=320;
		pVideo+=width;
	}
	video_flip();
}

void video_clear(void)
{
	memset(screen->pixels, 0, screen->pitch*screen->h);
}

char savename[256];
extern int frontend_run(void);

/* anota cada paso en arranque.log: si se cierra, la ultima linea dice donde */
static void paso(const char *texto)
{
	FILE *f = fopen("arranque.log", "a");
	if (!f) return;
	fprintf(f, "%s\n", texto);
	fclose(f);
}

/* si el programa truena, anota donde fue (para buscarlo con nm) */
static void al_tronar(int sig, siginfo_t *info, void *ctx)
{
	unsigned long pc = 0, lr = 0;
#ifdef __aarch64__
	ucontext_t *uc = (ucontext_t *)ctx;
	pc = uc->uc_mcontext.pc;
	lr = uc->uc_mcontext.regs[30];
#else
	(void)ctx;
#endif
	char t[200];
	int n = snprintf(t, sizeof(t), "FALLO senal=%d dir=%p pc=%lx lr=%lx ref=%lx\n",
	                 sig, info->si_addr, pc, lr, (unsigned long)&pcsx4all_exit);
	int fd = open("arranque.log", O_WRONLY | O_APPEND | O_CREAT, 0666);
	if (fd >= 0) {
		if (write(fd, t, n) < 0) {}
		close(fd);
	}
	signal(sig, SIG_DFL);        /* dejar que se cierre como siempre */
	raise(sig);
}

static void vigilar_fallos(void)
{
	static char pila[65536];     /* por si el fallo es la pila llena */
	stack_t ss;
	memset(&ss, 0, sizeof(ss));
	ss.ss_sp = pila;
	ss.ss_size = sizeof(pila);
	sigaltstack(&ss, NULL);

	struct sigaction sa;
	memset(&sa, 0, sizeof(sa));
	sa.sa_sigaction = al_tronar;
	sa.sa_flags = SA_SIGINFO | SA_ONSTACK;
	const int senales[] = { SIGSEGV, SIGBUS, SIGABRT, SIGFPE, SIGILL };
	for (unsigned i = 0; i < sizeof(senales)/sizeof(senales[0]); i++)
		sigaction(senales[i], &sa, NULL);
}

/* ---------- Reinicio completo del emulador entre juegos ----------
   El Makefile junta todas las variables del emulador (no las de port/ ni
   zlib) en las secciones emu_data y emu_bss. Se copian antes del primer
   juego y se restauran al salir: cada juego arranca como recien abierto. */
extern char __start_emu_data[] __attribute__((weak)), __stop_emu_data[] __attribute__((weak));
extern char __start_emu_bss[]  __attribute__((weak)), __stop_emu_bss[]  __attribute__((weak));
static char *copia_data = NULL, *copia_bss = NULL;

static void guardar_estado_inicial(void)
{
	size_t d = __stop_emu_data - __start_emu_data;
	size_t b = __stop_emu_bss - __start_emu_bss;
	if (!d || !b) { paso("AVISO: el Makefile no separo las variables del emulador"); return; }
	copia_data = (char *)malloc(d);
	copia_bss = (char *)malloc(b);
	if (!copia_data || !copia_bss) { paso("AVISO: sin memoria para la copia"); return; }
	memcpy(copia_data, __start_emu_data, d);
	memcpy(copia_bss, __start_emu_bss, b);
}

static void restaurar_estado_inicial(void)
{
	if (!copia_data || !copia_bss) return;
	memcpy(__start_emu_data, copia_data, __stop_emu_data - __start_emu_data);
	memcpy(__start_emu_bss, copia_bss, __stop_emu_bss - __start_emu_bss);
}

int main (int argc, char **argv)
{
	remove("arranque.log");
	char filename[256];
	const char *cdrfilename = NULL;

	filename[0] = '\0';
	savename[0] = '\0';
	
	Config.Xa=1;
	Config.Sio=0;
	Config.Mdec=0;
	Config.PsxAuto=1;
	Config.PsxType=0;
	Config.Cdda=1;
	Config.HLE=1;
#ifdef ANDROID
	Config.Cpu=0;
#else
	Config.Cpu=1;
#endif
	Config.SpuIrq=0;
	Config.RCntFix=0;
	Config.VSyncWA=0;

	#ifdef spu_dfxsound
	{
	extern int iDisStereo; iDisStereo=1;
	extern int iUseInterpolation; iUseInterpolation=0;
	extern int iUseReverb; iUseReverb=0;
	}
	#endif
	
	#ifdef gpu_dfxvideo
	extern int UseFrameLimit; UseFrameLimit=1;
	extern int UseFrameSkip; UseFrameSkip=0;
	extern int iFrameLimit; iFrameLimit=2;
	extern float fFrameRate; fFrameRate=200.0f;
	extern int iUseDither; iUseDither=0;
	extern int iUseFixes; iUseFixes=1;
	extern uint32_t dwCfgFixes; dwCfgFixes=32;
	#endif

	#ifdef gpu_drhell
	extern unsigned int autoFrameSkip; autoFrameSkip=1;
	extern signed int framesToSkip; framesToSkip=0;
	#endif
	
	#ifdef gpu_unai
	extern int skipCount; skipCount=2;
	extern bool enableAbbeyHack; enableAbbeyHack=false;
	extern int linesInterlace_user; linesInterlace_user=0;
	#endif
	
	//SetIsoFile("isos/rom.bin");
	
	SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_NOPARACHUTE);
	vigilar_fallos();
	
	atexit(SDL_Quit);

	guardar_estado_inicial();

	for (;;) {
		filename[0] = '\0';
		savename[0] = '\0';
		paso("--- lista de juegos");
		frontend_run();
		cdrfilename = GetIsoFile();
		paso(cdrfilename);

		paso("video");
		video_juego();
		SDL_WM_SetCaption("pcsx4all - SDL Version", "pcsx4all");
	
		paso("psxInit");
		if (psxInit() == -1) {
			printf("PSX emulator couldn't be initialized.\n");
			pcsx4all_exit();
		}

		paso("LoadPlugins");
		if (LoadPlugins() == -1) {
			printf("Failed loading plugins.\n");
			pcsx4all_exit();
		}

		paso("psxReset");
		psxReset();	
		paso("cargar disco");

		if (cdrfilename && cdrfilename[0]!='\0') { if (CheckCdrom() == -1) { printf("Failed checking ISO image.\n"); SetIsoFile(NULL); }
		else { if (LoadCdrom() == -1) { printf("Failed loading ISO image.\n"); SetIsoFile(NULL); } } }
		if (filename[0]!='\0') { if (Load(filename) == -1) { printf("Failed loading executable.\n"); filename[0]='\0'; } }
		if (cdrfilename && cdrfilename[0]!='\0') { printf("Running ISO image: %s.\n",cdrfilename); }
		if (filename[0]!='\0') { printf("Running executable: %s.\n",filename); }
		if ((!cdrfilename || cdrfilename[0]=='\0') && (filename[0]=='\0') && (Config.HLE==0)) { printf("Running BIOS.\n"); }

		paso("jugar");
		if (setjmp(volver_lista) == 0) {
			if ((cdrfilename && cdrfilename[0]!='\0') || (filename[0]!='\0') || (Config.HLE==0))
			{
				if (savename[0]) SaveState_filename=(char*)&savename;
#ifdef DEBUG_PCSX4ALL
				if (savename[0]) LoadState(savename);
#else
				if ((autosavestate) && (savename[0])) LoadState(savename);
#endif
				pcsx4all_prof_start(PCSX4ALL_PROF_CPU);
				psxCpu->Execute();
				pcsx4all_prof_end(PCSX4ALL_PROF_CPU);
			}
			pcsx4all_exit();
		}

		/* se pidio la lista de juegos: descargar el juego actual */
		if(SDL_MUSTLOCK(screen)) SDL_UnlockSurface(screen);
		paso("salir: CDR_close");
		CDR_close();
		paso("salir: ReleasePlugins");
		ReleasePlugins();
		paso("salir: psxShutdown");
		psxShutdown();
		paso("salir: reiniciar variables");
		restaurar_estado_inicial();
		toExit = toSaveState = toLoadState = 0;
	}
}

unsigned get_ticks(void)
{
	return clock();
}

void wait_ticks(unsigned s)
{
	SDL_Delay(s/1000000);
}

#include "font.h"

void DisplayChar ( Uint8 c, int x, Uint16 col)
{
    int line = (((c & 0x7f) - 32) >> 4) * font_height;
    int offset = (((c & 0x7f) - 32) & 15) * font_width;
    if (1)
    {
		int h, w, rws;
		Uint16 *s = (Uint16*)(screen->pixels)+x*font_width;
		rws = 320;
		for (h = 0; h < font_height; h++, line++,
			s += rws - font_width)
		{
			for (w = 0; w < font_width; w++, s++)
			{
				Uint8 p = font [line][offset + w];
				
				if (p == '#') *s=0xFFFF;
				if (p == '.') *s=0x00;
			}
		}
    }
}

void DrawString(char *c,int column,Uint16 color){
	int x = strlen(c);
	for(int i=0;i<x;i++){
		DisplayChar ( c[i], i+column*256,color);
	}
}

void port_printf(int x,int y,char *text)
{
	strncpy(fpstext,text,sizeof(fpstext)-1);
	fpstext[sizeof(fpstext)-1]='\0';
}

void port_sync(void)
{
}

void port_mute(void)
{
}
