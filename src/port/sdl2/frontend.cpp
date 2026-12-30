#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <sys/stat.h>
#include <unistd.h>
#include <dirent.h>

#include <SDL2/SDL.h>
#include "input.h"

#include "frontend_menu.h"
//#include "frontend_splash.h"
#include "frontend_font.h"

#include "config.h"
#include "port.h"
#include "r3000a.h"
#include "plugins.h"
#include "profiler.h"

/* Version que se muestra en el menu: cambiala aqui */
#define EMU_VERSION "PCSX4ALL v2.2"

/* Lista de juegos */
#define LIST_ROWS 21                 /* juegos visibles a la vez */
#define LIST_Y    45                 /* primera linea de la lista */
#define BAR_X     297                /* posicion horizontal de la barra */
#define BAR_W     6                  /* ancho de la barra */
#define BAR_H     (LIST_ROWS * 8)    /* alto: igual que la lista */

#define BIT(number) (1<<(number))
enum {
	WIZ_A = SDLK_RETURN,
	WIZ_B = BIT(21),
	WIZ_X = SDLK_BACKSPACE,
	WIZ_Y = BIT(23),
	WIZ_L = SDLK_LEFT,
	WIZ_R = SDLK_RIGHT,
	WIZ_MENU = BIT(9),
	WIZ_SELECT = BIT(8),
	WIZ_LEFT = BIT(16),
	WIZ_RIGHT = BIT(17),
	WIZ_UP = SDLK_UP,
	WIZ_DOWN = SDLK_DOWN,
	WIZ_VOLUP = BIT(10),
	WIZ_VOLDOWN = BIT(11),
	WIZ_HOME = BIT(13)
};

int game_num_avail=0;
static int last_game_selected=0;
char playemu[] = "pcsx4all\0";
char playgame[256] = "builtinn\0";
char frontend_filename[] = "frontend";
#define NUMGAMES 256
char games[NUMGAMES][256] = {0};

int wiz_freq=700;
int wiz_ramtweaks=0;
int wiz_framelimit=0;
int wiz_frameskip=0;
int wiz_interlace=0;
int wiz_sound=4;                     /* XA + CD-Audio */
int wiz_show_fps=1;
int wiz_psxclock=100;
int wiz_bias=0;
int wiz_core=0;
int wiz_gpu=0;
int wiz_bios=0;
int wiz_fixes=0;
int wiz_alt_fps=0;
int wiz_autosave=0;

#ifdef gpu_unai
extern bool frameLimit;
extern int skipCount;
extern bool alt_fps;
extern bool light;
extern bool blend;
extern bool enableAbbeyHack;
extern int linesInterlace_user;
extern bool progressInterlace;
#else
static bool frameLimit = false;
static int skipCount = 0;
static bool alt_fps = false;
static bool light = true;
static bool blend = true;
static bool enableAbbeyHack = false;
static int linesInterlace_user = 0;
static bool progressInterlace = false;
#endif

extern int SOUND_BUFFER_SIZE;
extern int audio_volume;             /* 0-100, definido en port.cpp */
/* teclas del juego, definidas en port.cpp */
extern int KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT,
           KEY_SQUARE, KEY_CIRCLE, KEY_TRIANGLE, KEY_CROSS,
           KEY_START, KEY_SELECT, KEY_L1, KEY_L2, KEY_R1, KEY_R2,
           KEY_SAVE, KEY_LOAD, KEY_SHOWFPS;
/* y sus botones del control */
extern int PAD_KEY_UP, PAD_KEY_DOWN, PAD_KEY_LEFT, PAD_KEY_RIGHT,
           PAD_KEY_SQUARE, PAD_KEY_CIRCLE, PAD_KEY_TRIANGLE, PAD_KEY_CROSS,
           PAD_KEY_START, PAD_KEY_SELECT, PAD_KEY_L1, PAD_KEY_L2, PAD_KEY_R1, PAD_KEY_R2,
           PAD_KEY_SAVE, PAD_KEY_LOAD, PAD_KEY_SHOWFPS;
extern SDL_Surface *screen;
extern char savename[256];

int SaveConfig(char *file);
int LoadConfig(char *file);

void wiz_video_flip(void){
	port_present(screen);
}

static void load_bmp_8bpp(unsigned char *in) 
{
	if (!screen || !screen->pixels || !in) return;
	Uint8 *dst = (Uint8*)screen->pixels;
	for (int y=0;y<240;y++)
		memcpy(dst + y*screen->pitch, in + y*320, 320);
}

void wiz_timer_delay(unsigned s)
{
	SDL_Delay(s);
}

static void wiz_text(int x, int y, char *text, int color)
{
	unsigned int i,l;
	Uint8 *s = (Uint8*)(screen->pixels);

	if (!screen || !screen->pixels || !text) return;
	s=s+x+y*screen->pitch;

	for (i=0;i<strlen(text);i++) {
		for (l=0;l<8;l++) {
			s[l*screen->pitch+0]=(fontdata8x8[((text[i])*8)+l]&0x80)?color:s[l*screen->pitch+0];
			s[l*screen->pitch+1]=(fontdata8x8[((text[i])*8)+l]&0x40)?color:s[l*screen->pitch+1];
			s[l*screen->pitch+2]=(fontdata8x8[((text[i])*8)+l]&0x20)?color:s[l*screen->pitch+2];
			s[l*screen->pitch+3]=(fontdata8x8[((text[i])*8)+l]&0x10)?color:s[l*screen->pitch+3];
			s[l*screen->pitch+4]=(fontdata8x8[((text[i])*8)+l]&0x08)?color:s[l*screen->pitch+4];
			s[l*screen->pitch+5]=(fontdata8x8[((text[i])*8)+l]&0x04)?color:s[l*screen->pitch+5];
			s[l*screen->pitch+6]=(fontdata8x8[((text[i])*8)+l]&0x02)?color:s[l*screen->pitch+6];
			s[l*screen->pitch+7]=(fontdata8x8[((text[i])*8)+l]&0x01)?color:s[l*screen->pitch+7];
		}
		s+=8;
	}
}

void wiz_gamelist_text_out(int x, int y, char *eltexto)
{
	char texto[33];
	strncpy(texto,eltexto,32);
	texto[32]=0;
	if (texto[0]!='-')
		wiz_text(x+1,y+1,texto,0);
	wiz_text(x,y,texto,255);
}

void wiz_gamelist_text_out_fmt(int x, int y, char* fmt, ...)
{
	char strOut[128];
	va_list marker;

	va_start(marker, fmt);
	vsprintf(strOut, fmt, marker);
	va_end(marker);

	wiz_gamelist_text_out(x, y, strOut);
}

unsigned int wiz_joystick_read(int n)
{
	(void)n;
	unsigned int res=0;
	int code=0, down=0, r;

	while ((r = port_event(&code, &down)) != IN_NONE) {
		if (r == IN_QUIT) exit(0);
		if (r != IN_KEY || !down) continue;
		/* "atras" puede llegar como Escape o como Retroceso */
		res = (code == SDLK_ESCAPE) ? SDLK_BACKSPACE : code;
	}
	return res;
}

/* como wiz_joystick_read, pero las direcciones reasignadas tambien sirven */
static unsigned long menu_read(void)
{
	int k = (int)wiz_joystick_read(0);

	/* botones tactiles y joystick sin perfil */
	if (k == PAD_TOUCH(4)) return SDLK_UP;
	if (k == PAD_TOUCH(6)) return SDLK_DOWN;
	if (k == PAD_TOUCH(7)) return SDLK_LEFT;
	if (k == PAD_TOUCH(5)) return SDLK_RIGHT;
	if (k == PAD_TOUCH(14)) return SDLK_RETURN;
	if (k == PAD_TOUCH(13)) return PAD_BTN(SDL_CONTROLLER_BUTTON_B);

	/* control: cruz y stick mueven, X confirma (CIRCULO regresa en opciones) */
	if (k == PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_UP)    || k == PAD_LS_UP)    return SDLK_UP;
	if (k == PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_DOWN)  || k == PAD_LS_DOWN)  return SDLK_DOWN;
	if (k == PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_LEFT)  || k == PAD_LS_LEFT)  return SDLK_LEFT;
	if (k == PAD_BTN(SDL_CONTROLLER_BUTTON_DPAD_RIGHT) || k == PAD_LS_RIGHT) return SDLK_RIGHT;
	if (k == PAD_BTN(SDL_CONTROLLER_BUTTON_A)) return SDLK_RETURN;

	/* flechas, Enter y atras siempre funcionan, sin importar el mapeo */
	if (!k || k == SDLK_UP || k == SDLK_DOWN || k == SDLK_LEFT || k == SDLK_RIGHT ||
	    k == SDLK_RETURN || k == SDLK_BACKSPACE)
		return k;
	if (k == KEY_UP)    return SDLK_UP;
	if (k == KEY_DOWN)  return SDLK_DOWN;
	if (k == KEY_LEFT)  return SDLK_LEFT;
	if (k == KEY_RIGHT) return SDLK_RIGHT;
	return k;
}

void wiz_deinit(void)
{
	SDL_Quit();
}

static void wiz_intro_screen(void) {
}

static void game_list_sort(void)
{
	int i = 0;
	int j = 0;
	char tmp[256];

	for(i = 0; i < game_num_avail; ++i)
	{
		for(j = i + 1; j < game_num_avail; ++j)
		{
			if(strcmp(games[i], games[j]) > 0)
			{
				strcpy(tmp,games[i]);
				strcpy(games[i],games[j]);
				strcpy(games[j],tmp);
			}
		}
	}
}

void game_list_init(void)
{
	DIR *d=opendir("isos");
	if (d)
	{
		struct dirent *actual=readdir(d);
		while(actual)
		{
			if (((strcasestr(actual->d_name,".bin")!=NULL) ||
				(strcasestr(actual->d_name,".img")!=NULL) ||
				(strcasestr(actual->d_name,".mdf")!=NULL) ||
				(strcasestr(actual->d_name,".iso")!=NULL)) &&
				(strstr(actual->d_name,".cfg")==NULL))
			{
				strcpy(games[game_num_avail],"isos/");
				strcat(games[game_num_avail],actual->d_name);
				game_num_avail++;
			}
			actual=readdir(d);
		}
		closedir(d);
	}
	d=opendir("exec");
	if (d)
	{
		struct dirent *actual=readdir(d);
		while(actual)
		{
			if (strstr(actual->d_name,".exe")!=NULL)
			{
				strcpy(games[game_num_avail],"exec/");
				strcat(games[game_num_avail],actual->d_name);
				game_num_avail++;
			}
			actual=readdir(d);
		}
		closedir(d);
	}

	if (game_num_avail)
	{
		game_list_sort();
	}
}

static void draw_version(void)
{
	char text[] = EMU_VERSION;
	/* arriba a la derecha, encima de "SELECT ISO" */
	wiz_gamelist_text_out(320 - 8 - 8 * (int)strlen(text), 6, text);
}

/* Nombre para mostrar: sin carpeta (isos/, exec/) y sin extension.
   games[] conserva la ruta completa para poder cargar el juego. */
static void game_title(const char *path, char *out, size_t size)
{
	const char *name = strrchr(path, '/');
	name = name ? name + 1 : path;
	snprintf(out, size, "%s", name);

	/* la extension se busca antes de recortar a la pantalla */
	const char *dot = strrchr(name, '.');
	if (dot && dot != name && (size_t)(dot - name) < size)
		out[dot - name] = '\0';
}

static void fill_rect(int x, int y, int w, int h, int color)
{
	SDL_Rect r;
	r.x = x; r.y = y; r.w = w; r.h = h;
	SDL_FillRect(screen, &r, color);
}

/* barra en (BAR_X, top) de alto h; first = primer elemento visible,
   rows = cuantos caben, total = cuantos hay */
static void draw_scrollbar(int top, int h, int first, int rows, int total)
{
	if (!screen || total <= 0) return;

	int thumb = h;                               /* todo cabe: barra llena */
	int y = top;
	if (total > rows) {
		thumb = h * rows / total;                /* proporcional a lo visible */
		if (thumb < 8) thumb = 8;
		y += (h - thumb) * first / (total - rows);
	}

	fill_rect(BAR_X, top, BAR_W, h, 255);                 /* borde */
	fill_rect(BAR_X + 1, top + 1, BAR_W - 2, h - 2, 0);   /* fondo */
	fill_rect(BAR_X, y, BAR_W, thumb, 255);               /* indicador */
}

static void game_list_view(int *pos) {
	int i;
	int view_pos;
	int aux_pos=0;
	int screen_y = LIST_Y;
	int screen_x = 38;

	load_bmp_8bpp(menu_bmp);

	if (*pos<0)
		*pos=game_num_avail-1;
	if (*pos>(game_num_avail-1))
		*pos=0;

	if (*pos<10) {
		view_pos=0;
	} else {
		if (*pos>game_num_avail-11) {
			view_pos=game_num_avail-LIST_ROWS;
			view_pos=(view_pos<0?0:view_pos);
		} else {
			view_pos=*pos-10;
		}
	}

	for (i=0;i<game_num_avail;i++) {
		if (aux_pos>=view_pos && aux_pos<view_pos+LIST_ROWS) {
			char title[33];                  /* 32 letras caben en pantalla */
			game_title(games[i], title, sizeof(title));
			wiz_gamelist_text_out( screen_x, screen_y, title);
			if (aux_pos==*pos) {
				wiz_gamelist_text_out( screen_x-10, screen_y,">" );
				wiz_gamelist_text_out( screen_x-13, screen_y-1,"-" );
			}
			screen_y+=8;
		}
		aux_pos++;
	}

	draw_scrollbar(LIST_Y, BAR_H, view_pos, LIST_ROWS, game_num_avail);
	draw_version();
}

/* ---------------- Configuracion ---------------- */

struct Settings {
	int bias, hle, fix, show_fps, volume;
};

/* nombre en el archivo, campo y limites validos */
static const struct {
	const char *key;
	int Settings::*field;
	int min, max;
} config_keys[] = {
	{ "BIAS",              &Settings::bias,         0, 16 },
	{ "Config.HLE",        &Settings::hle,          0, 1 },
	{ "Fix",               &Settings::fix,          0, 5 },
	{ "Show-FPS",          &Settings::show_fps,     0, 1 },
	{ "Volume",            &Settings::volume,       0, 100 },
};
#define CONFIG_KEYS ((int)(sizeof(config_keys)/sizeof(config_keys[0])))

static Settings get_settings(void)
{
	Settings s;
	s.bias = BIAS;                s.hle = Config.HLE;
	s.fix = wiz_fixes;            s.show_fps = wiz_show_fps;
	s.volume = audio_volume;
	return s;
}

static void set_settings(const Settings &s)
{
	BIAS = s.bias;                Config.HLE = s.hle;
	wiz_fixes = s.fix;            wiz_show_fps = s.show_fps;
	audio_volume = s.volume;
}

/* Devuelve 1 si se pudo guardar */
int SaveConfig(char *file)
{
	mkdir("conf", 0777);          /* si ya existe no pasa nada */
	FILE *f = fopen(file, "w");
	if (!f) return 0;

	Settings s = get_settings();
	for (int i = 0; i < CONFIG_KEYS; i++)
		fprintf(f, "%s=%d\n", config_keys[i].key, s.*config_keys[i].field);

	return fclose(f) == 0;
}

/* Las opciones que no esten en el archivo se quedan como estan */
int LoadConfig(char *file)
{
	FILE *f = fopen(file, "r");
	if (!f) return -1;

	Settings s = get_settings();
	char line[128];
	while (fgets(line, sizeof(line), f)) {
		char *eq = strchr(line, '=');
		if (!eq) continue;
		*eq = '\0';
		int v = atoi(eq + 1);
		for (int i = 0; i < CONFIG_KEYS; i++)
			if (!strcmp(line, config_keys[i].key) &&
			    v >= config_keys[i].min && v <= config_keys[i].max)
				s.*config_keys[i].field = v;
	}
	fclose(f);
	set_settings(s);
	return 1;
}

/* ---------------- Menu de opciones ---------------- */

/* Para agregar una opcion: ponla aqui, en option_text() y en change_option().
   Solo estan las que tienen efecto en este port: con la GPU por OpenGL y el
   interprete, las de salto de cuadros, entrelazado, tipo de GPU, tipo de CPU y
   tamano de buffer no hacian nada. El sonido va siempre completo (XA + CDDA). */
enum {
	OPT_VOLUME, OPT_SHOWFPS, OPT_BIAS, OPT_CORE, OPT_FIXES, OPT_KEYS,
	OPT_SAVE, OPT_CREDITS, OPT_BACK,
	OPT_COUNT
};

#define OPT_ROWS    12               /* filas visibles en el mapeo de botones */
#define OPT_Y       68               /* primera linea */
#define OPT_LINE    10               /* separacion entre lineas */
#define OPT_SEP     14               /* separacion en el menu de opciones */
#define OPT_LABEL_X 41
#define OPT_VALUE_X 169

/* escribe nombre y valor (maximo 15 letras el valor) de una opcion */
static void option_text(int opt, const char **label, char *value, size_t size)
{
	static const char *const fix_names[]   = { "None", "SIO IRQ Always", "SPU IRQ Always",
	                                           "PE2/V.Hearts", "InuYasha Battle", "Abe's Oddysee" };
	const char *text = NULL;
	int number = 0;

	*label = "";
	switch (opt) {
	case OPT_VOLUME:     *label = "Volume:";        snprintf(value, size, "%d%%", audio_volume); return;
	case OPT_SHOWFPS:    *label = "Show FPS:";      text = wiz_show_fps ? "On" : "Off"; break;
	case OPT_BIAS:       *label = "CPU Bias:";      if (BIAS) number = BIAS; else text = "Auto"; break;
	case OPT_CORE:       *label = "BIOS:";          text = Config.HLE ? "HLE (built-in)" : "scph1001.bin"; break;
	case OPT_FIXES:      *label = "Game Fix:";      text = fix_names[wiz_fixes]; break;
	case OPT_KEYS:       *label = "Buttons";        text = "Configure"; break;
	case OPT_SAVE:       *label = "Save Config";    text = ""; break;
	case OPT_CREDITS:    *label = "Credits";       text = ""; break;
	case OPT_BACK:       *label = "Game List";      text = ""; break;
	}
	if (text) snprintf(value, size, "%s", text);
	else      snprintf(value, size, "%d", number);
}

/* suma dir (-1 o +1) dando la vuelta entre 0 y max */
static int cycle(int v, int dir, int max)
{
	v += dir;
	if (v > max) return 0;
	if (v < 0) return max;
	return v;
}

static int limit(int v, int min, int max)
{
	return v < min ? min : (v > max ? max : v);
}

static void change_option(int opt, int dir)
{
	switch (opt) {
	case OPT_VOLUME:     audio_volume = limit(audio_volume + 10*dir, 0, 100); break;
	case OPT_SHOWFPS:    wiz_show_fps = !wiz_show_fps; break;
	case OPT_BIAS:       BIAS = cycle(BIAS, dir, 16); break;
	case OPT_CORE:       Config.HLE = !Config.HLE; break;
	case OPT_FIXES:      wiz_fixes = cycle(wiz_fixes, dir, 5); break;
	}
}

/* ---------------- Mapeo de botones ---------------- */

#define KEYS_FILE "conf/keys2.conf"    /* SDL2 usa otros codigos */

static const struct {
	const char *name;    /* como se muestra */
	const char *id;      /* como se guarda */
	int *key;            /* tecla */
	int *pad;            /* boton del control */
} buttons[] = {
	{ "Up", "UP", &KEY_UP, &PAD_KEY_UP },
	{ "Down", "DOWN", &KEY_DOWN, &PAD_KEY_DOWN },
	{ "Left", "LEFT", &KEY_LEFT, &PAD_KEY_LEFT },
	{ "Right", "RIGHT", &KEY_RIGHT, &PAD_KEY_RIGHT },
	{ "Cross", "CROSS", &KEY_CROSS, &PAD_KEY_CROSS },
	{ "Circle", "CIRCLE", &KEY_CIRCLE, &PAD_KEY_CIRCLE },
	{ "Square", "SQUARE", &KEY_SQUARE, &PAD_KEY_SQUARE },
	{ "Triangle", "TRIANGLE", &KEY_TRIANGLE, &PAD_KEY_TRIANGLE },
	{ "L1", "L1", &KEY_L1, &PAD_KEY_L1 },
	{ "R1", "R1", &KEY_R1, &PAD_KEY_R1 },
	{ "L2", "L2", &KEY_L2, &PAD_KEY_L2 },
	{ "R2", "R2", &KEY_R2, &PAD_KEY_R2 },
	{ "Start", "START", &KEY_START, &PAD_KEY_START },
	{ "Select", "SELECT", &KEY_SELECT, &PAD_KEY_SELECT },
	{ "Save State", "SAVE", &KEY_SAVE, &PAD_KEY_SAVE },
	{ "Load State", "LOAD", &KEY_LOAD, &PAD_KEY_LOAD },
	{ "Show FPS", "SHOWFPS", &KEY_SHOWFPS, &PAD_KEY_SHOWFPS },
};
#define BUTTONS ((int)(sizeof(buttons)/sizeof(buttons[0])))

#define MAP_KEY_X    129
#define MAP_PAD_X    209
#define ROW_DEFAULTS BUTTONS            /* fila "Restore defaults" */
#define ROW_BACK     (BUTTONS + 1)      /* fila "Back" */
#define MAP_COUNT    (BUTTONS + 2)

static int default_keys[BUTTONS], default_pads[BUTTONS];   /* las de port.cpp */

static int save_keys(void)
{
	mkdir("conf", 0777);
	FILE *f = fopen(KEYS_FILE, "w");
	if (!f) return 0;
	for (int i = 0; i < BUTTONS; i++)
		fprintf(f, "KEY_%s=%d\nPAD_%s=%d\n", buttons[i].id, *buttons[i].key,
		        buttons[i].id, *buttons[i].pad);
	return fclose(f) == 0;
}

static void load_keys(void)
{
	static bool have_defaults = false;
	if (!have_defaults) {
		for (int i = 0; i < BUTTONS; i++) {
			default_keys[i] = *buttons[i].key;
			default_pads[i] = *buttons[i].pad;
		}
		have_defaults = true;
	}

	FILE *f = fopen(KEYS_FILE, "r");
	if (!f) return;
	char line[128];
	while (fgets(line, sizeof(line), f)) {
		char *eq = strchr(line, '=');
		if (!eq || strlen(line) < 5) continue;
		*eq = '\0';
		int v = atoi(eq + 1);
		for (int i = 0; i < BUTTONS; i++) {
			if (strcmp(line + 4, buttons[i].id)) continue;
			/* Escape y Retroceso quedan reservadas para volver al menu */
			if (!strncmp(line, "KEY_", 4) && v > 0 && v != SDLK_ESCAPE && v != SDLK_BACKSPACE)
				*buttons[i].key = v;
			if (!strncmp(line, "PAD_", 4) && (v == 0 || IS_PAD(v)))
				*buttons[i].pad = v;
		}
	}
	fclose(f);
}

static void key_name(int key, char *out, size_t size)
{
	static const char *const pad_names[] = {
		"X", "Circle", "Square", "Triangle", "Share", "PS", "Options", "L3", "R3",
		"L1", "R1", "Up", "Down", "Left", "Right" };

	if (!key) snprintf(out, size, "-");
	else if (key == PAD_L2) snprintf(out, size, "L2");
	else if (key == PAD_R2) snprintf(out, size, "R2");
	else if (IS_JOY(key)) snprintf(out, size, "Joy %d", key - PAD_JOY(0));
	else if (IS_PAD(key)) {
		int b = key - PAD_BASE;
		if (b == 20) snprintf(out, size, "Touchpad");
		else if (b < 15) snprintf(out, size, "%s", pad_names[b]);
		else snprintf(out, size, "btn %d", b);
	} else {
		const char *n = SDL_GetKeyName((SDL_Keycode)key);
		if (n && *n) snprintf(out, size, "%s", n);
		else snprintf(out, size, "key %d", key & 0xffff);
	}
}

/* si ya lo usa otro boton, se intercambian: nunca quedan repetidos.
   Las teclas y el control se asignan por separado. */
static void assign_key(int button, int key)
{
	bool pad = IS_PAD(key);
	int *mine = pad ? buttons[button].pad : buttons[button].key;
	for (int i = 0; i < BUTTONS; i++) {
		int *other = pad ? buttons[i].pad : buttons[i].key;
		if (i != button && *other == key) *other = *mine;
	}
	*mine = key;
}

/* espera una pulsacion; 0 si se cancelo con atras o con el boton PS */
static int wait_key(const char *name)
{
	while (wiz_joystick_read(0)) {}          /* descartar pulsaciones previas */

	load_bmp_8bpp(menu_bmp);
	draw_version();
	wiz_gamelist_text_out_fmt(OPT_LABEL_X, 90,  "Press a key or pad button:");
	wiz_gamelist_text_out_fmt(OPT_LABEL_X, 110, "%s", name);
	wiz_gamelist_text_out_fmt(OPT_LABEL_X, 160, "<- or PS to cancel");
	wiz_video_flip();

	for (;;) {
		int k = (int)wiz_joystick_read(0);
		if (k == SDLK_BACKSPACE || k == PAD_BTN(SDL_CONTROLLER_BUTTON_GUIDE)) return 0;
		/* el stick izquierdo siempre son las direcciones: no se asigna */
		if (k && !IS_TOUCH(k) && !(k >= PAD_LS_UP && k <= PAD_LS_RIGHT)) return k;
		SDL_Delay(16);
	}
}

/* lista de botones: elegir uno y presionar la tecla nueva */
static void map_buttons(void)
{
	int selected = 0, first = 0;
	bool changed = false;
	const char *msg = "Select a button. <- to return";

	for (;;) {
		load_bmp_8bpp(menu_bmp);
		draw_version();
		wiz_gamelist_text_out_fmt(OPT_LABEL_X, 48, "Button");
		wiz_gamelist_text_out_fmt(MAP_KEY_X, 48, "Key");
		wiz_gamelist_text_out_fmt(MAP_PAD_X, 48, "Pad");

		if (selected < first) first = selected;
		if (selected >= first + OPT_ROWS) first = selected - OPT_ROWS + 1;

		for (int row = 0; row < OPT_ROWS && first+row < MAP_COUNT; row++) {
			int i = first + row;
			int y = OPT_Y + row*OPT_LINE;
			if (i == ROW_DEFAULTS)
				wiz_gamelist_text_out_fmt(OPT_LABEL_X, y, "Restore defaults");
			else if (i == ROW_BACK)
				wiz_gamelist_text_out_fmt(OPT_LABEL_X, y, "Back");
			else {
				char value[11];
				wiz_gamelist_text_out_fmt(OPT_LABEL_X, y, "%s", buttons[i].name);
				key_name(*buttons[i].key, value, 9);
				wiz_gamelist_text_out(MAP_KEY_X, y, value);
				key_name(*buttons[i].pad, value, sizeof(value));
				wiz_gamelist_text_out(MAP_PAD_X, y, value);
			}
			if (i == selected) wiz_gamelist_text_out_fmt(OPT_LABEL_X-16, y, " >");
		}

		draw_scrollbar(OPT_Y, OPT_ROWS*OPT_LINE - 2, first, OPT_ROWS, MAP_COUNT);
		wiz_gamelist_text_out_fmt(OPT_LABEL_X, 198, "%s", msg);
		wiz_video_flip();

		unsigned long k = menu_read();
		if (!k) { SDL_Delay(16); continue; }

		if (k == SDLK_UP)        selected = cycle(selected, -1, MAP_COUNT-1);
		else if (k == SDLK_DOWN) selected = cycle(selected,  1, MAP_COUNT-1);
		else if (k == SDLK_BACKSPACE || k == (unsigned long)KEY_CIRCLE ||
		         k == PAD_BTN(SDL_CONTROLLER_BUTTON_B) || k == PAD_BTN(SDL_CONTROLLER_BUTTON_GUIDE)) break;
		else if (k == SDLK_RETURN || k == (unsigned long)KEY_CROSS) {
			if (selected == ROW_BACK) break;
			if (selected == ROW_DEFAULTS) {
				for (int i = 0; i < BUTTONS; i++) {
					*buttons[i].key = default_keys[i];
					*buttons[i].pad = default_pads[i];
				}
				changed = true;
				msg = "Defaults restored";
			} else {
				int key = wait_key(buttons[selected].name);
				if (key) {
					assign_key(selected, key);
					changed = true;
					msg = "Assigned. <- to return";
				} else
					msg = "Cancelled";
			}
		}
	}

	/* se guarda solo al salir */
	if (changed) save_keys();
}

/* estas no se pueden cambiar con el juego ya arrancado */
static bool locked_in_game(int opt)
{
	return opt == OPT_CORE;
}

/* pasa las opciones elegidas al emulador; se puede llamar muchas veces */
static void apply_options(bool in_game)
{
	extern bool nullspu, show_fps;

	/* valores originales, para que no se acumulen entre un juego y otro */
	static bool saved = false;
	static int sio, spuirq, rcnt, vsync;
	if (!saved) {
		sio = Config.Sio;      spuirq = Config.SpuIrq;
		rcnt = Config.RCntFix; vsync = Config.VSyncWA;
		saved = true;
	}

	if (!in_game) {
		nullspu = false;
		Config.Xa = 0;               /* 0 = activado: audio XA y de CD */
		Config.Cdda = 0;
	}

	Config.Sio     = (wiz_fixes==1) ? 1 : sio;
	Config.SpuIrq  = (wiz_fixes==2) ? 1 : spuirq;
	Config.RCntFix = (wiz_fixes==3) ? 1 : rcnt;
	Config.VSyncWA = (wiz_fixes==4) ? 1 : vsync;
	enableAbbeyHack = (wiz_fixes==5);

	show_fps = wiz_show_fps;
}

/* Devuelve 1 para jugar (o seguir jugando) y 0 para ir a la lista.
   in_game = se abrio con el juego pausado */
/* ---------------- Creditos ---------------- */

/* Los autores salen de los avisos de copyright del codigo. Maximo 32 letras
   por linea, sin acentos (la fuente no los tiene). */
static void show_credits(void)
{
	static const struct { int x; const char *texto; } linea[] = {
		{ 41, "ANDROID PORT (SDL2, OpenGL ES)" }, { 57, "RetroPanda" },
		{ 41, "" },
		{ 41, "PCSX4ALL TEAM" },                  { 57, "Franxis, Chui, Unai" },
		{ 41, "PCSX / PCSX-df TEAM" },            { 57, "Ryan Schultz, Wei Mingzhi" },
		{ 57, "Gabriele Gorla, Blade_Arma" },
		{ 41, "GPU: Dr.Hell" },
		{ 41, "FONT: Snes9x Team" },
		{ 41, "ZLIB: J.Gailly, M.Adler" },
		{ 41, "" },
		{ 41, "Free software: GNU GPL" },
	};

	for (;;) {
		load_bmp_8bpp(menu_bmp);
		draw_version();
		wiz_gamelist_text_out_fmt(132, 46, "CREDITS");
		for (unsigned i = 0; i < sizeof(linea)/sizeof(linea[0]); i++)
			wiz_gamelist_text_out_fmt(linea[i].x, 62 + (int)i*10, "%s", linea[i].texto);
		wiz_gamelist_text_out_fmt(OPT_LABEL_X, 198, "Press any button to return");
		wiz_video_flip();
		if (menu_read()) return;
		SDL_Delay(16);
	}
}

static int show_options(bool in_game)
{
	unsigned long ExKey=0;
	int selected=0;
	const char *save_msg="";
	bool ask_quit=false;             /* salir del juego pide confirmar */
	char text[64];
	char fnameconf[512];

	snprintf(fnameconf,sizeof(fnameconf),"conf/%s.conf",games[last_game_selected]+5);

	if (!in_game) {
		/* cada juego empieza con los valores de fabrica y luego carga los suyos */
		static Settings defaults;
		static bool have_defaults=false;
		if (!have_defaults) { defaults=get_settings(); have_defaults=true; }
		set_settings(defaults);
		LoadConfig(fnameconf);
	}

	while(1)
	{
		load_bmp_8bpp(menu_bmp);
		draw_version();

		game_title(games[last_game_selected], text, 33);
		wiz_gamelist_text_out(OPT_LABEL_X, 48, text);

		for (int opt=0; opt<OPT_COUNT; opt++) {
			int y = OPT_Y + opt*OPT_SEP;
			const char *label;
			option_text(opt, &label, text, sizeof(text));
			if (opt == OPT_SAVE) snprintf(text, sizeof(text), "%s", save_msg);
			wiz_gamelist_text_out_fmt(OPT_LABEL_X, y, "%s", label);
			wiz_gamelist_text_out(OPT_VALUE_X, y, text);
			if (opt == selected) wiz_gamelist_text_out_fmt(OPT_LABEL_X-16, y, " >");
		}

		const char *footer = "Press to confirm, <- to return";
		if (in_game) footer = "Press to resume, <- game list";
		if (in_game && locked_in_game(selected)) footer = "Change it from the game list";
		if (ask_quit) footer = "Quit game? Press <- again";
		wiz_gamelist_text_out_fmt(OPT_LABEL_X, 198, "%s", footer);
		wiz_video_flip();

		ExKey=menu_read();
		if (!ExKey) { SDL_Delay(16); continue; }

		bool confirm = ExKey == WIZ_A || ExKey == WIZ_B || ExKey == WIZ_MENU ||
		               ExKey == (unsigned long)KEY_CROSS;
		bool back = ExKey == WIZ_X || ExKey == WIZ_Y || ExKey == WIZ_SELECT || ExKey == WIZ_HOME ||
		            ExKey == (unsigned long)KEY_CIRCLE || (confirm && selected == OPT_BACK) ||
		            ExKey == PAD_BTN(SDL_CONTROLLER_BUTTON_B) || ExKey == PAD_BTN(SDL_CONTROLLER_BUTTON_GUIDE);

		if (back) {
			if (!in_game || ask_quit) return 0;
			ask_quit = true;
			continue;
		}
		ask_quit = false;

		if (ExKey == WIZ_DOWN || ExKey == WIZ_UP) {
			selected = cycle(selected, ExKey == WIZ_DOWN ? 1 : -1, OPT_COUNT-1);
			save_msg = "";
		}
		else if (selected == OPT_KEYS && (confirm || ExKey == WIZ_R || ExKey == WIZ_L)) {
			map_buttons();
			save_msg = "";
		}
		else if (selected == OPT_CREDITS && (confirm || ExKey == WIZ_R || ExKey == WIZ_L)) {
			show_credits();
			save_msg = "";
		}
		else if (selected == OPT_SAVE && (confirm || ExKey == WIZ_R || ExKey == WIZ_L)) {
			save_msg = SaveConfig(fnameconf) ? "Saved!" : "Error";
		}
		else if (ExKey == WIZ_R || ExKey == WIZ_L) {
			if (!(in_game && locked_in_game(selected)))
				change_option(selected, ExKey == WIZ_R ? 1 : -1);
			save_msg = "";
		}
		else if (confirm) {
			apply_options(in_game);
			return 1;
		}
	}
}

/* pone la pantalla del menu (8 bits con su paleta) */
static void menu_video(void)
{
	screen = port_menu_surface();

	/* la paleta del fondo trae alfa 0; SDL2 la necesita opaca */
	SDL_Color pal[256];
	for (int i = 0; i < 256; i++) { pal[i] = menu_pal[i]; pal[i].a = 255; }
	SDL_SetPaletteColors(screen->format->palette, pal, 0, 256);
}

/* llamado desde port.cpp con el juego en pausa: 1 = seguir, 0 = ir a la lista */
int frontend_pause(void)
{
	menu_video();
	return show_options(true);
}

static void wiz_exit(void)
{
	wiz_deinit();
}

void select_game(char *emu, char *game)
{
	unsigned long ExKey;

	strcpy(game,"builtinn");
	wiz_video_flip();

	while(1)
	{
		game_list_view(&last_game_selected);
		wiz_video_flip();

		ExKey=menu_read();
		if (!ExKey) { SDL_Delay(16); continue; }

		if (ExKey == WIZ_X) { wiz_exit(); exit(0); }    /* atras en la lista: salir */
		if (ExKey == WIZ_UP) last_game_selected--;
		if (ExKey == WIZ_DOWN) last_game_selected++;
		if (ExKey == WIZ_L) last_game_selected-=21;
		if (ExKey == WIZ_R) last_game_selected+=21;

		if ((ExKey == WIZ_A) || (ExKey == WIZ_B) || (ExKey == (unsigned long)KEY_CROSS))
		{
			if (last_game_selected < 0) last_game_selected = 0;
			if (last_game_selected >= game_num_avail) last_game_selected = game_num_avail - 1;
			strcpy(game,games[last_game_selected]);
			SetIsoFile(game);
			snprintf(savename,sizeof(savename),"save/%s.sav",game+5);
			if(show_options(false))
			{
				break;
			}
		}
	}
}

#if 0
int main (int argc, char **argv)
#else
int frontend_run(void)
#endif
{
	menu_video();
	load_keys();

	/* Show intro screen */
	// LoadConfig("conf/default.conf");

	wiz_intro_screen();

	game_num_avail = 0;          /* se puede volver a entrar */
	game_list_init();
	if (game_num_avail==0)
	{
		wiz_video_flip();
		wiz_gamelist_text_out(35, 110, "ERROR: NO AVAILABLE GAMES FOUND");
		wiz_gamelist_text_out(35, 126, "Copy them to pcsx4all/isos/");
		wiz_video_flip();
		SDL_Delay(5000);
		wiz_exit();
		exit(0);
	}

	select_game(playemu,playgame);
	return 1;
}
