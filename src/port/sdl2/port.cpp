#include "port.h"
#include "r3000a.h"
#include "plugins.h"
#include "profiler.h"
#include <SDL2/SDL.h>
#include "input.h"
#include "perf.h"
#ifdef gpu_gles
#define GL_MIN_DEFINIR
#include "gl_min.h"
#endif
#include <time.h>

/* ---------- Medidor: en que se va el tiempo ---------- */
static unsigned long long perf_ns[P_TOTAL], perf_ult = 0;
static int perf_parte = P_CPU;

static unsigned long long perf_reloj(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned long long)t.tv_sec * 1000000000ull + t.tv_nsec;
}

extern "C" int perf_cambiar(int parte)
{
	unsigned long long ahora = perf_reloj();
	int antes = perf_parte;
	if (perf_ult) perf_ns[antes] += ahora - perf_ult;
	perf_ult = ahora;
	perf_parte = parte;
	return antes;
}

static void perf_reiniciar(void)
{
	memset(perf_ns, 0, sizeof(perf_ns));
	perf_ult = 0;
	perf_parte = P_CPU;
}
#include <cstring>
#include <cstdio>
#include <stdint.h>
#include <setjmp.h>
#include <signal.h>
#include <ucontext.h>
#include <unistd.h>
#include <sys/syscall.h>
#include <fcntl.h>
#include <sys/stat.h>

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

/* los mismos, para el control (se cambian en el menu Buttons) */
int PAD_KEY_UP = PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP),
    PAD_KEY_DOWN = PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN),
    PAD_KEY_LEFT = PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT),
    PAD_KEY_RIGHT = PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT),
    PAD_KEY_CROSS = PAD_BTN(SDL_CONTROLLER_BUTTON_A),
    PAD_KEY_CIRCLE = PAD_BTN(SDL_CONTROLLER_BUTTON_B),
    PAD_KEY_SQUARE = PAD_BTN(SDL_CONTROLLER_BUTTON_X),
    PAD_KEY_TRIANGLE = PAD_BTN(SDL_CONTROLLER_BUTTON_Y),
    PAD_KEY_L1 = PAD_BTN(SDL_CONTROLLER_BUTTON_LEFTSHOULDER),
    PAD_KEY_R1 = PAD_BTN(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER),
    PAD_KEY_L2 = PAD_L2,
    PAD_KEY_R2 = PAD_R2,
    PAD_KEY_START = PAD_BTN(SDL_CONTROLLER_BUTTON_START),
    PAD_KEY_SELECT = PAD_BTN(SDL_CONTROLLER_BUTTON_BACK),
    PAD_KEY_SAVE = 0, PAD_KEY_LOAD = 0, PAD_KEY_SHOWFPS = 0;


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

static void paso(const char *texto);
static jmp_buf volver_lista;        /* para salir del juego sin cerrar */
extern int frontend_pause(void);

/* ---------- Video: se dibuja en 320x240 y SDL2 lo escala a la pantalla ---------- */

static void dibujar_tactil(int an, int al);
static const char *texto_fps(void);
static int ver_tactil = 1;             /* se oculta al usar un control */
static SDL_Window *ventana = NULL;
static SDL_Renderer *render = NULL;
static SDL_Texture *textura = NULL;
static SDL_Surface *sup_juego = NULL, *sup_menu = NULL, *sup_conv = NULL;

#ifdef gpu_gles
static SDL_GLContext ctx_render = NULL, ctx_gl = NULL;
#endif
static void paso(const char *texto);

static void video_iniciar(void)
{
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");          /* pixeles nitidos */
	ventana = SDL_CreateWindow("pcsx4all", SDL_WINDOWPOS_UNDEFINED, SDL_WINDOWPOS_UNDEFINED,
	                           640, 480, SDL_WINDOW_FULLSCREEN_DESKTOP);
	if (ventana) render = SDL_CreateRenderer(ventana, -1, 0);
	if (render) {
		textura = SDL_CreateTexture(render, SDL_PIXELFORMAT_RGB565,
		                            SDL_TEXTUREACCESS_STREAMING, 320, 240);
	}
	sup_juego = SDL_CreateRGBSurface(0, 320, 240, 16, 0xF800, 0x07E0, 0x001F, 0);
	sup_menu  = SDL_CreateRGBSurface(0, 320, 240, 8, 0, 0, 0, 0);
	sup_conv  = SDL_CreateRGBSurface(0, 320, 240, 16, 0xF800, 0x07E0, 0x001F, 0);
	if (!textura || !sup_juego || !sup_menu || !sup_conv) {
		printf("No se pudo iniciar el video: %s\n", SDL_GetError());
		paso("fallo el video");
		paso(SDL_GetError());
		exit(1);
	}
#ifdef gpu_gles
	SDL_RenderClear(render);
	ctx_render = SDL_GL_GetCurrentContext();   /* el de SDL_Renderer */
#endif
}

SDL_Surface *port_menu_surface(void) { return sup_menu; }

/* donde va la imagen 4:3 en una pantalla de an x al */
static SDL_Rect marco_imagen(int an, int al)
{
	SDL_Rect dst;                              /* imagen centrada en 4:3 */
	dst.h = al; dst.w = al * 4 / 3;
	if (dst.w > an) { dst.w = an; dst.h = an * 3 / 4; }
	dst.x = (an - dst.w) / 2; dst.y = (al - dst.h) / 2;
	if (al > an) dst.y = al * 6 / 100;          /* vertical: imagen arriba */
	return dst;
}

#ifdef gpu_gles
static void presentar_gl(void);
#endif

void port_present(SDL_Surface *surf)
{
#ifdef gpu_gles
	if (surf == sup_juego && ctx_gl) { presentar_gl(); return; }
	if (ctx_render) SDL_GL_MakeCurrent(ventana, ctx_render);
#endif
	if (surf == sup_menu) {                    /* el menu es de 8 bits */
		SDL_BlitSurface(sup_menu, NULL, sup_conv, NULL);
		surf = sup_conv;
	}
	SDL_UpdateTexture(textura, NULL, surf->pixels, surf->pitch);
	int an = 320, al = 240;
	SDL_GetRendererOutputSize(render, &an, &al);
	SDL_Rect dst = marco_imagen(an, al);

	SDL_SetRenderDrawColor(render, 0, 0, 0, 255);
	SDL_RenderClear(render);
	SDL_RenderCopy(render, textura, NULL, &dst);
	if (ver_tactil) dibujar_tactil(an, al);
	SDL_RenderPresent(render);
}

static void video_juego(void)
{
	screen = sup_juego;
	SCREEN = (unsigned short *)screen->pixels;
#ifdef gpu_gles
	if (ctx_gl) SDL_GL_MakeCurrent(ventana, ctx_gl);
#endif
}

/* ---------- Botones en la pantalla tactil ---------- */

#include "font.h"

/* Cada boton tiene dos posiciones. Vertical: x es fraccion del ancho.
   Horizontal: x se mide desde la izquierda (positivo) o la derecha (negativo).
   En ambos casos y se mide desde abajo, y todo lo demas en "unidades": el lado
   corto de la pantalla. bit -1 = cruz direccional, -2 = menu */
struct Tactil { int bit; const char *nombre; float r, vx, vy, hx, hy; };
static const Tactil botones[] = {
	{ -1,            "",     0.200f,  0.24f, 0.52f,   0.24f, 0.36f },
	{ DKEY_CROSS,    "X",    0.085f,  0.77f, 0.33f,  -0.25f, 0.19f },
	{ DKEY_CIRCLE,   "O",    0.085f,  0.90f, 0.52f,  -0.10f, 0.34f },
	{ DKEY_SQUARE,   "[]",   0.085f,  0.64f, 0.52f,  -0.40f, 0.34f },
	{ DKEY_TRIANGLE, "/\\",  0.085f,  0.77f, 0.71f,  -0.25f, 0.49f },
	{ DKEY_L1,       "L1",   0.085f,  0.11f, 0.90f,   0.12f, 0.69f },
	{ DKEY_L2,       "L2",   0.085f,  0.11f, 1.10f,   0.12f, 0.88f },
	{ DKEY_R1,       "R1",   0.085f,  0.89f, 0.90f,  -0.12f, 0.69f },
	{ DKEY_R2,       "R2",   0.085f,  0.89f, 1.10f,  -0.12f, 0.88f },
	{ DKEY_SELECT,   "SEL",  0.070f,  0.38f, 0.11f,   0.10f, 0.08f },
	{ DKEY_START,    "ST",   0.070f,  0.62f, 0.11f,  -0.10f, 0.08f },
	{ -2,            "MENU", 0.070f,  0.50f, 1.05f,   0.34f, 0.89f },
};
#define N_TACTIL (int)(sizeof(botones) / sizeof(botones[0]))
#define N_DEDOS  10

static struct { int activo; long long id; float x, y; } dedos[N_DEDOS];
static unsigned tactil_antes = 0;      /* bits 0-15 botones, 16 = menu */

/* centro y radio en pixeles para una pantalla de an x al */
static void tactil_pos(const Tactil &b, int an, int al, int *cx, int *cy, int *r)
{
	int vertical = al > an;
	int u = vertical ? an : al;
	if (vertical) *cx = (int)(b.vx * an);
	else          *cx = (int)(b.hx < 0 ? an + b.hx * u : b.hx * u);
	*cy = al - (int)((vertical ? b.vy : b.hy) * u);
	*r = (int)(b.r * u);
}

/* que botones estan tocados por el conjunto de dedos */
static unsigned tactil_leer(void)
{
	int an = 320, al = 240;
	unsigned m = 0;
	SDL_GetRendererOutputSize(render, &an, &al);
	for (int d = 0; d < N_DEDOS; d++) {
		if (!dedos[d].activo) continue;
		for (int i = 0; i < N_TACTIL; i++) {
			const Tactil &b = botones[i];
			int cx, cy, r;
			tactil_pos(b, an, al, &cx, &cy, &r);
			float dx = dedos[d].x * an - cx;
			float dy = dedos[d].y * al - cy;
			float alcance = r * 1.15f;
			if (dx * dx + dy * dy > alcance * alcance) continue;
			if (b.bit == -1) {
				float zona = r * 0.30f;
				if (dx < -zona) m |= 1u << DKEY_LEFT;
				if (dx >  zona) m |= 1u << DKEY_RIGHT;
				if (dy < -zona) m |= 1u << DKEY_UP;
				if (dy >  zona) m |= 1u << DKEY_DOWN;
			}
			else if (b.bit == -2) m |= 1u << 16;
			else m |= 1u << b.bit;
		}
	}
	return m;
}

static void dedo(long long id, float x, float y, int abajo)
{
	int libre = -1, d = -1;
	for (int i = 0; i < N_DEDOS; i++) {
		if (dedos[i].activo && dedos[i].id == id) d = i;
		else if (!dedos[i].activo && libre < 0) libre = i;
	}
	if (d < 0) d = libre;
	if (d < 0) return;
	dedos[d].activo = abajo;
	dedos[d].id = id;
	dedos[d].x = x;
	dedos[d].y = y;
}

/* Los botones se dibujan una sola vez en una textura y en cada cuadro se
   pegan de un golpe, para no gastar tiempo en cientos de lineas */
#define ESCALA_TACTIL 4
#define COLOR_TACTIL  0xC0A0A0A0u      /* ARGB */

static SDL_Texture *tex_tactil = NULL;
static int tex_an = 0, tex_al = 0;

static void punto(SDL_Surface *s, int x, int y)
{
	SDL_Rect p = { x, y, 1, 1 };
	SDL_FillRect(s, &p, COLOR_TACTIL);
}

static void linea(SDL_Surface *s, int x0, int y0, int x1, int y1)
{
	int dx = abs(x1 - x0), dy = abs(y1 - y0), n = dx > dy ? dx : dy;
	for (int i = 0; i <= n; i++)
		punto(s, x0 + (x1 - x0) * i / (n ? n : 1), y0 + (y1 - y0) * i / (n ? n : 1));
}

static void texto_tactil(SDL_Surface *s, const char *t, int cx, int cy)
{
	int n = (int)strlen(t);
	int x0 = cx - n * font_width / 2, y0 = cy - font_height / 2;
	for (int c = 0; c < n; c++) {
		int fila = (((t[c] & 0x7f) - 32) >> 4) * font_height;
		int col = (((t[c] & 0x7f) - 32) & 15) * font_width;
		for (int h = 0; h < font_height; h++)
			for (int w = 0; w < font_width; w++)
				if (font[fila + h][col + w] == '#')
					punto(s, x0 + c * font_width + w, y0 + h);
	}
}

static void marco(SDL_Surface *s, int cx, int cy, int r)
{
	/* octagono */
	int c = r * 41 / 100;
	int px[9] = { -c, c, r, r, c, -c, -r, -r, -c };
	int py[9] = { -r, -r, -c, c, r, r, c, -c, -r };
	for (int i = 0; i < 8; i++)
		linea(s, cx + px[i], cy + py[i], cx + px[i+1], cy + py[i+1]);
}

/* los botones en una superficie (se amplia ESCALA_TACTIL veces al mostrarla) */
static SDL_Surface *superficie_tactil(int an, int al)
{
	int w = an / ESCALA_TACTIL, h = al / ESCALA_TACTIL;
	SDL_Surface *s = SDL_CreateRGBSurface(0, w, h, 32,
	                     0x00FF0000, 0x0000FF00, 0x000000FF, 0xFF000000);
	if (!s) return NULL;
	SDL_FillRect(s, NULL, 0);                      /* transparente */
	for (int i = 0; i < N_TACTIL; i++) {
		const Tactil &b = botones[i];
		int cx, cy, r;
		tactil_pos(b, w, h, &cx, &cy, &r);
		marco(s, cx, cy, r);
		if (b.bit == -1) {
			texto_tactil(s, "^", cx, cy - r * 2 / 3);
			texto_tactil(s, "v", cx, cy + r * 2 / 3);
			texto_tactil(s, "<", cx - r * 2 / 3, cy);
			texto_tactil(s, ">", cx + r * 2 / 3, cy);
		}
		else texto_tactil(s, b.nombre, cx, cy);
	}
	return s;
}

static void dibujar_tactil(int an, int al)
{
	if (!tex_tactil || tex_an != an || tex_al != al) {
		SDL_Surface *s = superficie_tactil(an, al);
		if (!s) return;
		if (tex_tactil) SDL_DestroyTexture(tex_tactil);
		tex_tactil = SDL_CreateTextureFromSurface(render, s);
		SDL_FreeSurface(s);
		if (!tex_tactil) return;
		SDL_SetTextureBlendMode(tex_tactil, SDL_BLENDMODE_BLEND);
		tex_an = an;
		tex_al = al;
	}
	SDL_RenderCopy(render, tex_tactil, NULL, NULL);
}

#ifdef gpu_gles
/* ---------- Presentacion con OpenGL ES (la GPU del telefono) ---------- */

static PortImagen img_gpu;
static int hay_img_gpu = 0;
static GLui prog_p = 0, tex_soft = 0, tex_botones = 0, tex_texto = 0;
static GLi uni_pantalla = -1;
static int botones_an = 0, botones_al = 0;
static int texto_an = 0;
static char texto_puesto[64] = "";

void port_gl_error(const char *texto)
{
	paso(texto);
	FILE *f = fopen("gpu_gles.log", "a");
	if (f) { fprintf(f, "ERROR: %s\n", texto); fclose(f); }
	printf("gpu_gles: %s\n", texto);
	char aviso[700];
	snprintf(aviso, sizeof(aviso), "No se pudo usar la GPU de este telefono.\n\n%s", texto);
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "PCSX4ALL", aviso, NULL);
	exit(1);
}

void port_imagen_gpu(const PortImagen *img)
{
	hay_img_gpu = img != NULL;
	if (img) img_gpu = *img;
}

/* crea (una sola vez) el contexto propio y lo deja activo */
int port_gl_activar(void)
{
	if (ctx_gl) return SDL_GL_MakeCurrent(ventana, ctx_gl) == 0;

	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	ctx_gl = SDL_GL_CreateContext(ventana);
	if (!ctx_gl) return 0;
	SDL_GL_MakeCurrent(ventana, ctx_gl);
	SDL_GL_SetSwapInterval(0);              /* el ritmo lo marca el audio */
#define F(r, n, a) gl##n = (r (*) a)SDL_GL_GetProcAddress("gl" #n); \
	if (!gl##n) port_gl_error("falta gl" #n);
	GL_FUNCIONES
#undef F

	static const char *const atr[] = { "pos", "uv" };
	char error[500] = "";
	prog_p = gl_programa(
		"attribute vec2 pos; attribute vec2 uv; uniform vec2 pantalla; varying vec2 v;\n"
		"void main(){ v = uv; gl_Position = vec4(pos.x*2.0/pantalla.x - 1.0,\n"
		"  1.0 - pos.y*2.0/pantalla.y, 0.0, 1.0); }\n",
		"precision mediump float; uniform sampler2D img; varying vec2 v;\n"
		"void main(){ gl_FragColor = texture2D(img, v); }\n",
		atr, 2, error, sizeof(error));
	if (!prog_p) port_gl_error(error);
	uni_pantalla = glGetUniformLocation(prog_p, "pantalla");
	FILE *f = fopen("gpu_gles.log", "w");
	if (f) {
		fprintf(f, "GPU: %s\nversion: %s\n", (const char *)glGetString(0x1F01),
		        (const char *)glGetString(0x1F02));
		fclose(f);
	}
	return 1;
}

/* dibuja la textura actual en el rectangulo x,y,w,h de la pantalla */
static void pegar(float x, float y, float w, float h, float u0, float v0, float u1, float v1)
{
	const float p[12] = { x, y,  x + w, y,  x, y + h,  x + w, y,  x + w, y + h,  x, y + h };
	const float t[12] = { u0, v0, u1, v0, u0, v1, u1, v0, u1, v1, u0, v1 };
	glVertexAttribPointer(0, 2, 0x1406, 0, 0, p);
	glVertexAttribPointer(1, 2, 0x1406, 0, 0, t);
	glDrawArrays(4, 0, 6);
}

/* Los botones tactiles: solo los recuadros donde hay algo dibujado. Mezclar la
   capa a pantalla completa hacia trabajar a la GPU en millones de pixeles
   transparentes en cada cuadro. La textura de los botones debe estar activa. */
static void pegar_botones(int an, int al)
{
	static float p[N_TACTIL * 12], t[N_TACTIL * 12];
	const int w = an / ESCALA_TACTIL, h = al / ESCALA_TACTIL;
	int n = 0;
	for (int i = 0; i < N_TACTIL; i++) {
		int cx, cy, r;
		tactil_pos(botones[i], w, h, &cx, &cy, &r);
		int x0 = cx - r - 2, y0 = cy - r - 2, x1 = cx + r + 3, y1 = cy + r + 3;
		if (x0 < 0) x0 = 0;
		if (y0 < 0) y0 = 0;
		if (x1 > w) x1 = w;
		if (y1 > h) y1 = h;
		if (x1 <= x0 || y1 <= y0) continue;
		float u0 = (float)x0 / w, v0 = (float)y0 / h;
		float u1 = (float)x1 / w, v1 = (float)y1 / h;
		float a = u0 * an, b = v0 * al, c = u1 * an, d = v1 * al;
		const float pp[12] = { a, b,  c, b,  a, d,  c, b,  c, d,  a, d };
		const float tt[12] = { u0, v0, u1, v0, u0, v1, u1, v0, u1, v1, u0, v1 };
		memcpy(p + n * 12, pp, sizeof(pp));
		memcpy(t + n * 12, tt, sizeof(tt));
		n++;
	}
	glVertexAttribPointer(0, 2, 0x1406, 0, 0, p);
	glVertexAttribPointer(1, 2, 0x1406, 0, 0, t);
	glDrawArrays(4, 0, n * 6);
}

static void presentar_gl(void)
{
	SDL_GL_MakeCurrent(ventana, ctx_gl);
	int an = 320, al = 240;
	SDL_GL_GetDrawableSize(ventana, &an, &al);
	SDL_Rect d = marco_imagen(an, al);

	glBindFramebuffer(0x8D40, 0);
	glDisable(0x0C11 /*SCISSOR*/);
	glDisable(0x0BE2 /*BLEND*/);
	glViewport(0, 0, an, al);
	glClearColor(0, 0, 0, 1);
	glClear(0x4000);
	glUseProgram(prog_p);
	glUniform2f(uni_pantalla, (float)an, (float)al);
	for (GLui i = 2; i < 8; i++) glDisableVertexAttribArray(i);
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	glActiveTexture(0x84C0);
	glPixelStorei(0x0CF5, 2);

	if (hay_img_gpu) {
		glBindTexture(0x0DE1, img_gpu.tex);
		pegar(d.x, d.y + img_gpu.arriba * d.h, d.w, img_gpu.alto * d.h,
		      img_gpu.u0, img_gpu.v0, img_gpu.u1, img_gpu.v1);
	} else {                                 /* video de 24 bits, armado en SCREEN */
		if (!tex_soft) tex_soft = gl_textura(320, 240, 0x1907 /*RGB*/, 0x8363 /*565*/, NULL);
		glBindTexture(0x0DE1, tex_soft);
		glTexSubImage2D(0x0DE1, 0, 0, 0, 320, 240, 0x1907, 0x8363, sup_juego->pixels);
		pegar(d.x, d.y, d.w, d.h, 0, 0, 1, 1);
	}

	if (show_fps && texto_fps()[0]) {
		const char *t = texto_fps();
		if (!tex_texto || strcmp(t, texto_puesto)) {
			static Uint32 pix[64 * 16 * 32];
			int n = (int)strlen(t);
			if (n > 63) n = 63;
			int w = n * font_width;
			for (int i = 0; i < w * font_height; i++) pix[i] = 0xFF000000u;
			for (int c = 0; c < n; c++) {
				int fila = (((t[c] & 0x7f) - 32) >> 4) * font_height;
				int col = (((t[c] & 0x7f) - 32) & 15) * font_width;
				for (int h = 0; h < font_height; h++)
					for (int k = 0; k < font_width; k++)
						if (font[fila + h][col + k] == '#')
							pix[h * w + c * font_width + k] = 0xFFFFFFFFu;
			}
			if (tex_texto) glDeleteTextures(1, &tex_texto);
			tex_texto = gl_textura(w, font_height, 0x1908, 0x1401, pix);
			texto_an = w;
			snprintf(texto_puesto, sizeof(texto_puesto), "%s", t);
		}
		float e = d.w / 320.0f;
		glBindTexture(0x0DE1, tex_texto);
		pegar(d.x, d.y, texto_an * e, font_height * e, 0, 0, 1, 1);
	}

	if (ver_tactil) {
		if (!tex_botones || botones_an != an || botones_al != al) {
			SDL_Surface *s = superficie_tactil(an, al);
			if (s) {
				if (tex_botones) glDeleteTextures(1, &tex_botones);
				glPixelStorei(0x0CF5, 4);
				tex_botones = gl_textura(s->w, s->h, 0x1908, 0x1401, s->pixels);
				SDL_FreeSurface(s);
				botones_an = an;
				botones_al = al;
			}
		}
		if (tex_botones) {
			glEnable(0x0BE2);
			glBlendFunc(0x0302, 0x0303);
			glBindTexture(0x0DE1, tex_botones);
			pegar_botones(an, al);
			glDisable(0x0BE2);
		}
	}
	SDL_GL_SwapWindow(ventana);
}
#endif

/* ---------- Registro para saber que entrada llega (eventos.log) ---------- */

static void anotar_evento(const char *formato, int a, int b)
{
	static int lineas = 0;
	if (lineas >= 300) return;
	FILE *f = fopen("eventos.log", "a");
	if (!f) return;
	fprintf(f, formato, a, b);
	fputc('\n', f);
	fclose(f);
	lineas++;
}

/* controles que SDL2 no reconoce como GameController */
static SDL_JoystickID sueltos[8];
static int n_sueltos = 0;

static int es_suelto(SDL_JoystickID id)
{
	for (int i = 0; i < n_sueltos; i++)
		if (sueltos[i] == id) return 1;
	return 0;
}

static void abrir_control(int indice)
{
	const char *nombre = SDL_JoystickNameForIndex(indice);
	FILE *f = fopen("eventos.log", "a");
	if (f) {
		fprintf(f, "control %d: %s (GameController: %s)\n", indice, nombre ? nombre : "?",
		        SDL_IsGameController(indice) ? "si" : "no");
		fclose(f);
	}
	if (SDL_IsGameController(indice)) {
		SDL_GameControllerOpen(indice);
	} else {
		SDL_Joystick *j = SDL_JoystickOpen(indice);
		if (j && n_sueltos < 8 && !es_suelto(SDL_JoystickInstanceID(j)))
			sueltos[n_sueltos++] = SDL_JoystickInstanceID(j);
	}
}

/* ---------- Entrada: teclado y control ---------- */

static int cola_code[64], cola_down[64], cola_n = 0, cola_i = 0;
static int eje_estado[SDL_CONTROLLER_AXIS_MAX];

static void encolar(int code, int down)
{
	if (cola_n < 64) { cola_code[cola_n] = code; cola_down[cola_n] = down; cola_n++; }
}

/* convierte sticks y gatillos en "botones" */
static void eje(int axis, int valor)
{
	int neg = 0, pos = 0;
	if (axis == SDL_CONTROLLER_AXIS_LEFTX)             { neg = PAD_LS_LEFT; pos = PAD_LS_RIGHT; }
	else if (axis == SDL_CONTROLLER_AXIS_LEFTY)        { neg = PAD_LS_UP;   pos = PAD_LS_DOWN; }
	else if (axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT)  pos = PAD_L2;
	else if (axis == SDL_CONTROLLER_AXIS_TRIGGERRIGHT) pos = PAD_R2;
	else return;

	/* dos umbrales: entra al 50% y sale al 35%, para que no tiemble */
	int antes = eje_estado[axis], ahora = antes;
	if (valor > 16000) ahora = 1;
	else if (valor < -16000) ahora = -1;
	else if (valor < 11500 && valor > -11500) ahora = 0;
	if (ahora == antes) return;

	if (antes == 1 && pos) encolar(pos, 0);
	if (antes == -1 && neg) encolar(neg, 0);
	if (ahora == 1 && pos) encolar(pos, 1);
	if (ahora == -1 && neg) encolar(neg, 1);
	eje_estado[axis] = ahora;
}

int port_event(int *code, int *down)
{
	SDL_Event e;
	for (;;) {
		if (cola_i < cola_n) {
			*code = cola_code[cola_i];
			*down = cola_down[cola_i];
			cola_i++;
			return IN_KEY;
		}
		cola_i = cola_n = 0;
		if (!SDL_PollEvent(&e)) return IN_NONE;

		switch (e.type) {
		case SDL_QUIT:
			return IN_QUIT;
		case SDL_FINGERDOWN:
		case SDL_FINGERUP:
		case SDL_FINGERMOTION: {
			if (e.type == SDL_FINGERDOWN) {
				ver_tactil = 1;
				anotar_evento("toque en %d%%, %d%%", (int)(e.tfinger.x * 100), (int)(e.tfinger.y * 100));
			}
			dedo(e.tfinger.fingerId, e.tfinger.x, e.tfinger.y, e.type != SDL_FINGERUP);
			unsigned ahora = tactil_leer(), cambio = ahora ^ tactil_antes;
			for (int i = 0; i <= 16; i++)
				if (cambio & (1u << i))
					encolar(i == 16 ? PAD_BTN(SDL_CONTROLLER_BUTTON_GUIDE) : PAD_TOUCH(i),
					        (ahora >> i) & 1);
			tactil_antes = ahora;
			break;
		}
		case SDL_KEYDOWN:
		case SDL_KEYUP: {
			if (e.key.repeat) break;
			int k = (int)e.key.keysym.sym;
			if (e.type == SDL_KEYDOWN) anotar_evento("tecla %d (scancode %d)", k, (int)e.key.keysym.scancode);
			if (k == SDLK_AC_BACK) k = SDLK_ESCAPE;      /* atras de Android */
			if (k == 0) k = 0x10000000 + (int)e.key.keysym.scancode;
			encolar(k, e.type == SDL_KEYDOWN);
			break;
		}
		case SDL_JOYDEVICEADDED:
			abrir_control(e.jdevice.which);
			break;
		case SDL_JOYBUTTONDOWN:
		case SDL_JOYBUTTONUP: {
			int baja = e.type == SDL_JOYBUTTONDOWN;
			if (baja) anotar_evento("joystick %d boton %d", (int)e.jbutton.which, e.jbutton.button);
			if (!es_suelto(e.jbutton.which)) break;   /* llega como GameController */
			if (baja) ver_tactil = 0;
			/* 0-3 se toman como X, circulo, cuadro y triangulo; el resto se asigna en Buttons */
			encolar(e.jbutton.button < 4 ? PAD_BTN(e.jbutton.button) : PAD_JOY(e.jbutton.button), baja);
			break;
		}
		case SDL_JOYHATMOTION: {
			if (!es_suelto(e.jhat.which)) break;
			static int antes = 0;
			int v = e.jhat.value, cambio = v ^ antes;
			if (cambio & SDL_HAT_UP)    encolar(PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP),    !!(v & SDL_HAT_UP));
			if (cambio & SDL_HAT_DOWN)  encolar(PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN),  !!(v & SDL_HAT_DOWN));
			if (cambio & SDL_HAT_LEFT)  encolar(PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT),  !!(v & SDL_HAT_LEFT));
			if (cambio & SDL_HAT_RIGHT) encolar(PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT), !!(v & SDL_HAT_RIGHT));
			antes = v;
			break;
		}
		case SDL_JOYAXISMOTION:
			if (es_suelto(e.jaxis.which) && e.jaxis.axis < 2) eje(e.jaxis.axis, e.jaxis.value);
			break;
		case SDL_CONTROLLERDEVICEREMOVED: {
			SDL_GameController *c = SDL_GameControllerFromInstanceID(e.cdevice.which);
			if (c) SDL_GameControllerClose(c);
			memset(eje_estado, 0, sizeof(eje_estado));
			return IN_UNPLUG;
		}
		case SDL_CONTROLLERBUTTONDOWN:
		case SDL_CONTROLLERBUTTONUP:
			if (e.type == SDL_CONTROLLERBUTTONDOWN) {
				ver_tactil = 0;
				anotar_evento("control %d boton %d", (int)e.cbutton.which, e.cbutton.button);
			}
			encolar(PAD_BTN(e.cbutton.button), e.type == SDL_CONTROLLERBUTTONDOWN);
			break;
		case SDL_CONTROLLERAXISMOTION:
			eje(e.caxis.axis, e.caxis.value);
			break;
		}
	}
}

/* direcciones del stick: se llevan aparte para no soltar las de la cruz */
static unsigned short stick = 0xffff;
static unsigned short tactil_pad = 0xffff;

/* pone o quita un boton de PlayStation segun la tecla o boton recibido */
static void boton(int code, int down, int tecla, int pad, int bit)
{
	if (code != tecla && code != pad) return;
	if (down) pad1 &= ~(1 << bit);
	else      pad1 |= (1 << bit);
}

static void boton_stick(int code, int down, int cual, int bit)
{
	if (code != cual) return;
	if (down) stick &= ~(1 << bit);
	else      stick |= (1 << bit);
}

/* pausa el juego y abre las opciones */
static void abrir_menu(void)
{
	SDL_PauseAudio(1);
	int seguir = frontend_pause();
	video_juego();
	pad1 = pad2 = stick = tactil_pad = 0xffff;   /* lo que se solto en el menu */
	SDL_PauseAudio(0);
	perf_reiniciar();            /* el tiempo del menu no cuenta */
	if (!seguir) longjmp(volver_lista, 1);
}

void pad_update(void)
{
	int menu = 0, code = 0, down = 0, r;
	while ((r = port_event(&code, &down)) != IN_NONE) {
		if (r == IN_QUIT) {
			if (autosavestate) { toExit = 1; toSaveState = 1; }
			else pcsx4all_exit();
			continue;
		}
		if (r == IN_UNPLUG) { pad1 = stick = 0xffff; ver_tactil = 1; continue; }

		boton(code, down, KEY_UP,       PAD_KEY_UP,       DKEY_UP);
		boton(code, down, KEY_DOWN,     PAD_KEY_DOWN,     DKEY_DOWN);
		boton(code, down, KEY_LEFT,     PAD_KEY_LEFT,     DKEY_LEFT);
		boton(code, down, KEY_RIGHT,    PAD_KEY_RIGHT,    DKEY_RIGHT);
		boton(code, down, KEY_SQUARE,   PAD_KEY_SQUARE,   DKEY_SQUARE);
		boton(code, down, KEY_CIRCLE,   PAD_KEY_CIRCLE,   DKEY_CIRCLE);
		boton(code, down, KEY_TRIANGLE, PAD_KEY_TRIANGLE, DKEY_TRIANGLE);
		boton(code, down, KEY_CROSS,    PAD_KEY_CROSS,    DKEY_CROSS);
		boton(code, down, KEY_L1,       PAD_KEY_L1,       DKEY_L1);
		boton(code, down, KEY_L2,       PAD_KEY_L2,       DKEY_L2);
		boton(code, down, KEY_R1,       PAD_KEY_R1,       DKEY_R1);
		boton(code, down, KEY_R2,       PAD_KEY_R2,       DKEY_R2);
		boton(code, down, KEY_START,    PAD_KEY_START,    DKEY_START);
		boton(code, down, KEY_SELECT,   PAD_KEY_SELECT,   DKEY_SELECT);
		if (IS_TOUCH(code)) {               /* el bit va dentro del codigo */
			if (down) tactil_pad &= ~(1 << (code - PAD_TOUCH(0)));
			else      tactil_pad |=  (1 << (code - PAD_TOUCH(0)));
		}
		boton_stick(code, down, PAD_LS_UP,    DKEY_UP);
		boton_stick(code, down, PAD_LS_DOWN,  DKEY_DOWN);
		boton_stick(code, down, PAD_LS_LEFT,  DKEY_LEFT);
		boton_stick(code, down, PAD_LS_RIGHT, DKEY_RIGHT);
		if (!down) continue;

		if (code == KEY_SHOWFPS || code == PAD_KEY_SHOWFPS) show_fps = !show_fps;
		if (code == SDLK_9) grabar = 1;
		if ((code == KEY_LOAD || code == PAD_KEY_LOAD) && !toLoadState && !toSaveState) toLoadState = 1;
		if ((code == KEY_SAVE || code == PAD_KEY_SAVE) && !toLoadState && !toSaveState) toSaveState = 1;

		/* atras, boton PS, o SELECT + START a la vez */
		if (code == SDLK_ESCAPE || code == SDLK_BACKSPACE ||
		    code == PAD_BTN(SDL_CONTROLLER_BUTTON_GUIDE)) menu = 1;
		if (!(pad1 & tactil_pad & (1 << DKEY_SELECT)) && !(pad1 & tactil_pad & (1 << DKEY_START))) menu = 1;
	}
	if (menu) abrir_menu();
}

unsigned short pad_read(int num)
{
	if (num==0) return pad1 & stick & tactil_pad; else return pad2;
}

/* ---------- Audio: anillo de muestras s16 mono con velocidad adaptable ---------- */

#define RB_SIZE    16384u            /* muestras, potencia de 2 */
#define RB_MASK    (RB_SIZE - 1u)
#define RB_MAXIMO  10240u            /* tope del objetivo (~464 ms) */
#define RB_FRENO   6554u             /* frenado maximo: 10% en 16.16 */

static short *sound_buffer = NULL;
static volatile unsigned rb_w = 0, rb_r = 0;
static unsigned rb_frac = 0;         /* posicion entre dos muestras, 16 bits */
static int sound_initted = 0;
/* muestras que se intenta tener guardadas; empieza en ~278 ms y sube si hay cortes */
static volatile unsigned rb_objetivo = 5120u;
static volatile unsigned rafaga_max = 0; /* muestras que SDL pide de golpe */
static volatile int sound_running = 0;

/* para rendimiento.log: que pasa con el audio en cada segundo */
static volatile unsigned aud_llamadas = 0;   /* veces que SDL pidio audio */
static volatile unsigned aud_bloques = 0;    /* bloques que entrego el SPU */
static volatile unsigned aud_pico = 0;       /* muestra mas fuerte */
static unsigned sin_mostrar = 0;             /* cuadros que no se enviaron a pantalla */
static Uint32 ultima_espera = 0;             /* ultima vez que sobro tiempo */

static void sound_mix(void *unused, Uint8 *stream, int len) {
	(void)unused;
	aud_llamadas++;
	short *out = (short *)stream;
	unsigned n = (unsigned)len / 2u, i = 0;

	static Uint32 ultimo = 0;
	static unsigned rafaga = 0, llamadas = 0;
	Uint32 t = SDL_GetTicks();
	rafaga = (t - ultimo < 5u) ? rafaga + n : n;
	ultimo = t;
	if (++llamadas > 200u && rafaga > rafaga_max) rafaga_max = rafaga;

	/* Freno: solo cuando el colchon baja de la mitad. Antes se frenaba con
	   cualquier faltante, casi siempre, y el tono subia y bajaba como una cinta
	   apretada. El nivel se suaviza y el freno cambia poco a poco. */
	static int nivel = 0;                /* colchon suavizado, en muestras */
	static int paso_act = 65536;         /* 65536 = velocidad normal */

	if (sound_running && sound_buffer) {
		unsigned r = rb_r, avail = rb_w - r;

		int mitad = (int)(rb_objetivo / 2u);
		if (!nivel) nivel = (int)avail;
		nivel += ((int)avail - nivel) / 4;
		int quiero = 65536;
		if (nivel < mitad) {
			int freno = (int)RB_FRENO * (mitad - nivel) / (mitad / 2);
			if (freno > (int)RB_FRENO) freno = (int)RB_FRENO;
			quiero -= freno;
		}
		int cambio = quiero - paso_act;
		if (cambio > 660) cambio = 660;      /* 1% por llamada como mucho */
		if (cambio < -660) cambio = -660;
		paso_act += cambio;
		unsigned step = (unsigned)paso_act;

		for (; i < n && rb_w - r >= 2u; i++) {
			int a = sound_buffer[r & RB_MASK];
			int b = sound_buffer[(r + 1u) & RB_MASK];
			out[i] = (short)(a + (((b - a) * (int)(rb_frac >> 1)) >> 15));
			rb_frac += step;
			r += rb_frac >> 16;
			rb_frac &= 0xffffu;
		}
		rb_r = r;
		if (i < n) { cortes++; sound_running = 0; nivel = 0; }
	}
	for (; i < n; i++) out[i] = 0;
}

void sound_init(void) {
#ifndef spu_null
	if (sound_initted) return;
	sound_initted = 1;

	SDL_AudioSpec fmt;
	memset(&fmt, 0, sizeof(fmt));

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

	/* sin formato "obtenido": SDL2 convierte al formato que pedimos */
	if (SDL_OpenAudio(&fmt, NULL) < 0) {
		sound_initted = 0;
		return;
	}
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
	aud_bloques++;
	for (long i = 0; i < lBytes / 2; i++) {
		int v = ((const short *)pSound)[i];
		if (v < 0) v = -v;
		if ((unsigned)v > aud_pico) aud_pico = (unsigned)v;
	}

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
	PERF(P_ESP);
	for (unsigned t = 0; sound_running && rb_w - rb_r > rb_objetivo && t < 200u; t++)
	{
		SDL_Delay(1);
		ultima_espera = SDL_GetTicks();
	}
	fin_anterior = SDL_GetTicks();
#endif
}

/* Limitador de respaldo: solo se usa cuando el audio no esta marcando el ritmo */
static void Fps_sincronizar(u32 frame_ms)
{
	PERF(P_ESP);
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
static const char *texto_fps(void) { return fps_overlay; }
#ifdef gpu_gles
extern "C" const char *gpu_info(void);
#endif

/* ---------- En que nucleo corre el emulador ----------
   Los telefonos tienen nucleos rapidos y lentos. Se pide usar los rapidos
   (salvo que exista el archivo "sin_nucleos") y se anota donde corre. */
static unsigned leer_cpu(unsigned n, const char *dato)
{
	char ruta[96];
	unsigned v = 0;
	snprintf(ruta, sizeof(ruta), "/sys/devices/system/cpu/cpu%u/cpufreq/%s", n, dato);
	FILE *f = fopen(ruta, "r");
	if (!f) return 0;
	if (fscanf(f, "%u", &v) != 1) v = 0;
	fclose(f);
	return v;                                  /* en kHz */
}

static void usar_nucleos_rapidos(void)
{
	unsigned maximo[32], mayor = 0, menor = ~0u;
	unsigned long mascara = 0;
	for (unsigned i = 0; i < 32; i++) {
		maximo[i] = leer_cpu(i, "cpuinfo_max_freq");
		if (!maximo[i]) continue;
		if (maximo[i] > mayor) mayor = maximo[i];
		if (maximo[i] < menor) menor = maximo[i];
	}
	for (unsigned i = 0; i < 32; i++)
		if (maximo[i] > menor) mascara |= 1ul << i;    /* todos menos los lentos */

	const char *que = "no se pudo saber cuales son los rapidos";
	if (access("sin_nucleos", F_OK) == 0) que = "desactivado (existe sin_nucleos)";
	else if (mayor && mayor != menor)
		que = syscall(__NR_sched_setaffinity, 0, sizeof(mascara), &mascara) == 0
		      ? "fijado a los rapidos" : "Android no lo permitio";
	FILE *f = fopen("rendimiento.log", "a");
	if (f) {
		fprintf(f, "nucleos: %s (mascara %lx, rapido %u MHz, lento %u MHz)\n",
		        que, mascara, mayor / 1000, mayor ? menor / 1000 : 0);
		fclose(f);
	}
}

static void anotar_nucleo(FILE *f)
{
	unsigned n = 0;
	if (syscall(__NR_getcpu, &n, NULL, NULL) != 0) return;
	fprintf(f, " nucleo=%u %u/%uMHz", n, leer_cpu(n, "scaling_cur_freq") / 1000,
	        leer_cpu(n, "cpuinfo_max_freq") / 1000);
}

static void anotar_audio(FILE *f)
{
	anotar_nucleo(f);
	static unsigned cortes_antes = 0;
	unsigned c = cortes;
#ifdef gpu_gles
	fputs(gpu_info(), f);
	fprintf(f, " bias=%u", (unsigned)BIAS);
#endif
	fprintf(f, " | pide=%u spu=%u cortes=%u anillo=%u/%u suena=%d pico=%u saltados=%u\n",
	        aud_llamadas, aud_bloques, c - cortes_antes, rb_w - rb_r, rb_objetivo,
	        sound_running, aud_pico, sin_mostrar);
	sin_mostrar = 0;
	cortes_antes = c;
	aud_llamadas = aud_bloques = aud_pico = 0;
}

static void fps_contar(void)
{
	static Uint32 inicio = 0;
	static unsigned cuadros = 0;
	Uint32 ahora = SDL_GetTicks();

	if (inicio == 0) inicio = ahora;
	cuadros++;

	if (ahora - inicio >= 1000u) {
		unsigned fps = (unsigned)((cuadros * 1000u) / (ahora - inicio));
		/* porcentaje del tiempo en cada parte durante el ultimo segundo */
		unsigned pc[P_TOTAL];
		unsigned long long total = 0;
		perf_cambiar(perf_parte);
		for (int i = 0; i < P_TOTAL; i++) total += perf_ns[i];
		for (int i = 0; i < P_TOTAL; i++)
			pc[i] = total ? (unsigned)(perf_ns[i] * 100 / total) : 0;
		memset(perf_ns, 0, sizeof(perf_ns));

		snprintf(fps_overlay, sizeof(fps_overlay), "FPS:%u CPU%u GPU%u SPU%u IMG%u ESP%u",
		         fps, pc[P_CPU], pc[P_GPU], pc[P_SPU], pc[P_IMG], pc[P_ESP]);
		FILE *f = fopen("rendimiento.log", "a");
		if (f) { fputs(fps_overlay, f); anotar_audio(f); fclose(f); }
		cuadros = 0;
		inicio = ahora;
	}
}

void video_flip(void)
{
	fps_contar();
#ifndef gpu_gles
	if (show_fps) DrawString(fps_overlay,0,0);
#endif

	/* Si el emulador va atrasado (el anillo de audio se esta vaciando) no se
	   envia este cuadro a la pantalla, para recuperar tiempo. Nunca dos
	   seguidos. El juego se dibuja igual, asi que no hay errores graficos. */
	static int saltado = 0;
	/* atrasado de verdad: el anillo bajo y ademas hace rato que no sobra tiempo */
	int atrasado = sound_running && rb_w - rb_r < rb_objetivo * 3u / 4u &&
	               SDL_GetTicks() - ultima_espera > 100u;
	if (atrasado && !saltado) {
		saltado = 1;
		sin_mostrar++;
	} else {
		saltado = 0;
		PERF(P_IMG);
		port_present(screen);
	}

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

/* los registros crecen con cada partida: si pasan de 512 KB se guarda el
   anterior como .ant y se empieza de nuevo */
static void rotar(const char *nombre)
{
	struct stat st;
	char anterior[64];
	if (stat(nombre, &st) != 0 || st.st_size < 512 * 1024) return;
	snprintf(anterior, sizeof(anterior), "%s.ant", nombre);
	rename(nombre, anterior);
}

/* Todo vive en pcsx4all/, en la raiz del almacenamiento: juegos, partidas,
   configuracion, tarjetas de memoria, BIOS y registros. Se crea si no existe,
   para que funcione igual instalado como APK. */
static void preparar_carpetas(void)
{
	static const char *const raices[] = { "/storage/emulated/0/pcsx4all", "/sdcard/pcsx4all" };
	for (int i = 0; i < 2; i++) {
		mkdir(raices[i], 0777);      /* si ya existe no pasa nada */
		if (chdir(raices[i]) == 0) break;
	}
	mkdir("isos", 0777);
	mkdir("save", 0777);
	mkdir("conf", 0777);
	rotar("rendimiento.log");
	rotar("eventos.log");
}

/* sin permiso de almacenamiento no se pueden leer juegos ni guardar nada */
static void revisar_permiso(void)
{
	FILE *f = fopen("conf/prueba.tmp", "w");
	if (f) { fclose(f); remove("conf/prueba.tmp"); return; }
	SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_WARNING, "PCSX4ALL",
		"No puedo escribir en la carpeta pcsx4all.\n\n"
		"Da el permiso de Almacenamiento a la app (Ajustes, Aplicaciones, "
		"Permisos) y abrela de nuevo.", NULL);
}

int main (int argc, char **argv)
{
	preparar_carpetas();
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
	
	SDL_SetHint(SDL_HINT_ACCELEROMETER_AS_JOYSTICK, "0");
	SDL_SetHint("SDL_ANDROID_TRAP_BACK_BUTTON", "1");
	SDL_SetHint(SDL_HINT_ORIENTATIONS, "LandscapeLeft LandscapeRight");
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER | SDL_INIT_NOPARACHUTE) < 0) {
		paso("fallo SDL_Init");
		paso(SDL_GetError());
		return 1;
	}
	vigilar_fallos();
	remove("eventos.log");
	{
		SDL_version v;
		SDL_GetVersion(&v);
		anotar_evento("SDL 2.0.%d, controles al iniciar: %d", v.patch, SDL_NumJoysticks());
	}
	video_iniciar();
	revisar_permiso();
	usar_nucleos_rapidos();
	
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
		paso("salir: CDR_close");
		CDR_close();
		paso("salir: ReleasePlugins");
		ReleasePlugins();
		paso("salir: psxShutdown");
		psxShutdown();
#ifdef PGO_ENTRENAR
		/* Entrenando: cerrar aqui mismo, para que los datos del perfil se
		   guarden antes de que se reinicien las variables (y los contadores). */
		SDL_Quit();
		exit(0);
#endif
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
