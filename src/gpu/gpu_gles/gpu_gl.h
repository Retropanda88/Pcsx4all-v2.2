/***********************************************************************
*  Dibujo de la GPU de PS1 con OpenGL ES 2.0
*
*  - La VRAM (1024x512) vive en una textura RGBA sobre la que se dibuja.
*    R,G,B = los 5 bits de cada color; A = bit de mascara.
*  - "fuente" es una copia de la VRAM de la CPU, para leer texturas y paletas.
*  - La VRAM de la CPU (FrameBuffer) solo se actualiza desde la GPU cuando
*    alguien la necesita (mosaicos "sucios" de 32x16).
*  Las reglas de color y de bordes imitan a gpu_drhell.
***********************************************************************/

#define MAX_VERT   24000
#define MOS_AN     32
#define MOS_AL     16

struct GVert {
	short x, y;
	float u, v;
	Uint8 r, g, b, a;
	short px, py, cx, cy;          /* pagina de textura y paleta */
	Uint8 wx, wy, ox, oy;          /* ventana de textura */
	Uint8 modo, crudo, mezcla, mascara;
};

static GVert *lote = NULL;
static int n_vert = 0;
static int tijera[4];              /* x0,y0,x1,y1 del lote pendiente */
static Uint32 sucio[512 / MOS_AL]; /* la GPU tiene algo mas nuevo que la CPU */
static Uint16 *paso16 = NULL;
static Uint8 *paso32 = NULL;
static GLui tex_vram = 0, tex_fuente = 0, fbo = 0, prog = 0;
static GLui tex_copia = 0, prog_copia = 0;
static unsigned cont_copias = 0;
static unsigned cont_lotes = 0, cont_lecturas = 0, cont_subidas = 0;
/* diagnostico: por que se leyo la GPU y cuanto tardo */
enum { M_TEXTURA, M_PALETA, M_COPIAR, M_LEER, M_PELICULA, M_GUARDAR, M_TOTAL };
static int motivo = M_GUARDAR;
static unsigned cont_motivo[M_TOTAL], us_lecturas = 0;
static int ult_rect[M_TOTAL][4];

static unsigned reloj_us(void)
{
	struct timespec t;
	clock_gettime(CLOCK_MONOTONIC, &t);
	return (unsigned)(t.tv_sec * 1000000ull + t.tv_nsec / 1000u);
}

/* ---------- Shaders ---------- */

static const char *const atributos[] = { "pos", "uv", "col", "pag", "ven", "modo" };

static const char *codigo_vs =
	"attribute vec2 pos; attribute vec2 uv; attribute vec4 col;\n"
	"attribute vec4 pag; attribute vec4 ven; attribute vec4 modo;\n"
	"varying vec2 v_uv; varying vec4 v_col; varying vec4 v_pag;\n"
	"varying vec4 v_ven; varying vec4 v_modo;\n"
	"void main(){ v_uv = uv; v_col = col; v_pag = pag; v_ven = ven; v_modo = modo;\n"
	/* los puntos de la PS1 son enteros y los de GL van a la mitad del pixel;
	   el pequeno corrimiento hace que entren los bordes izquierdo y de arriba */
	"  vec2 p = pos + vec2(0.4375, 0.46875);\n"
	"  gl_Position = vec4(p.x/512.0 - 1.0, p.y/256.0 - 1.0, 0.0, 1.0); }\n";

static const char *codigo_fs =
	"#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
	"precision highp float;\n"
	"#else\n"
	"precision mediump float;\n"
	"#endif\n"
	"#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
	"uniform highp sampler2D vram;\n"
	"#else\n"
	"uniform sampler2D vram;\n"
	"#endif\n"
	"varying vec2 v_uv; varying vec4 v_col; varying vec4 v_pag;\n"
	"varying vec4 v_ven; varying vec4 v_modo;\n"
	"float palabra(float x, float y){\n"
	"  vec4 t = texture2D(vram, vec2((mod(x,1024.0)+0.5)/1024.0, (y+0.5)/512.0));\n"
	"  return floor(t.r*255.0+0.5) + floor(t.a*255.0+0.5)*256.0; }\n"
	"void main(){\n"
	"  vec4 fondo = FONDO;\n"
	"  vec4 m = floor(v_modo + 0.5);\n"            /* modo, crudo, mezcla, mascara */
	"  if (m.w > 1.5 && fondo.a > 0.5) discard;\n"
	"  vec3 luz = floor(v_col.rgb*255.0 + 0.5);\n"
	"  vec3 f; float stp = 1.0;\n"
	"  if (m.x < 0.5) {\n"
	"    f = m.y > 0.5 ? floor(luz/8.0) : floor(luz*15.0/128.0);\n"
	"  } else {\n"
	"    vec4 pg = floor(v_pag + 0.5); vec4 vt = floor(v_ven + 0.5);\n"
	"    vec2 p = mod(floor(v_uv), 256.0);\n"
	"    p = mod(p, vt.xy + 1.0) + vt.zw;\n"
	"    float c;\n"
	"    if (m.x < 1.5) {\n"                       /* 4 bits */
	"      float w = palabra(pg.x + floor(p.x/4.0), pg.y + p.y);\n"
	"      float d = mod(p.x, 4.0);\n"
	"      float div = d < 0.5 ? 1.0 : d < 1.5 ? 16.0 : d < 2.5 ? 256.0 : 4096.0;\n"
	"      c = palabra(pg.z + mod(floor(w/div), 16.0), pg.w);\n"
	"    } else if (m.x < 2.5) {\n"                /* 8 bits */
	"      float w = palabra(pg.x + floor(p.x/2.0), pg.y + p.y);\n"
	"      float i = mod(p.x, 2.0) < 0.5 ? mod(w, 256.0) : floor(w/256.0);\n"
	"      c = palabra(pg.z + i, pg.w);\n"
	"    } else c = palabra(pg.x + p.x, pg.y + p.y);\n"
	"    if (c < 0.5) discard;\n"
	"    stp = floor(c/32768.0);\n"
	"    f = vec3(mod(c,32.0), mod(floor(c/32.0),32.0), mod(floor(c/1024.0),32.0));\n"
	"    if (m.y < 0.5) f = min(floor(f*luz/128.0), 31.0);\n"
	"  }\n"
	"  if (m.z > 0.5 && stp > 0.5) {\n"
	"    vec3 b = floor(fondo.rgb*31.0 + 0.5);\n"
	"    if (m.z < 1.5)      f = floor(b/2.0) + floor(f/2.0);\n"
	"    else if (m.z < 2.5) f = min(b + f, 31.0);\n"
	"    else if (m.z < 3.5) f = max(b - f, 0.0);\n"
	"    else                f = min(b + floor(f/4.0), 31.0);\n"
	"  }\n"
	"  SALIDA = vec4(f/31.0, mod(m.w, 2.0));\n"
	"}\n";

/* ---------- Creacion ---------- */

/* la extension exacta (no otra que empiece igual) */
static int tiene(const char *lista, const char *nombre)
{
	size_t n = strlen(nombre);
	for (const char *p = lista; p && (p = strstr(p, nombre)); p += n)
		if (p[n] == ' ' || p[n] == 0) return 1;
	return 0;
}

static void gl_crear(void)
{
	if (!port_gl_activar()) port_gl_error("no hay contexto OpenGL ES 2.0");

	const char *ext = (const char *)glGetString(0x1F03);
	/* dos formas de leer el fondo; si una no compila se prueba la otra */
	static const char *const nombre[2] = { "GL_ARM_shader_framebuffer_fetch",
	                                       "GL_EXT_shader_framebuffer_fetch" };
	static const char *const cabeza[2] = {
		"#extension GL_ARM_shader_framebuffer_fetch : require\n"
		"#define FONDO gl_LastFragColorARM\n#define SALIDA gl_FragColor\n",
		"#extension GL_EXT_shader_framebuffer_fetch : require\n"
		"#define FONDO gl_LastFragData[0]\n#define SALIDA gl_FragData[0]\n" };
	static char fs[6000];
	char error[500] = "la GPU no puede leer el fondo (framebuffer_fetch); usa gpu_drhell";
	prog = 0;
	for (int i = 0; i < 2 && !prog; i++) {
		if (!tiene(ext, nombre[i])) continue;
		snprintf(fs, sizeof(fs), "%s%s", cabeza[i], codigo_fs);
		prog = gl_programa(codigo_vs, fs, atributos, 6, error, sizeof(error));
	}
	if (!prog) port_gl_error(error);
	glUseProgram(prog);
	glUniform1i(glGetUniformLocation(prog, "vram"), 0);

	lote = (GVert *)malloc(sizeof(GVert) * MAX_VERT);
	paso16 = (Uint16 *)malloc(1024 * 512 * 2);
	paso32 = (Uint8 *)calloc(1024 * 512, 4);
	if (!lote || !paso16 || !paso32) port_gl_error("sin memoria para la GPU");

	glActiveTexture(0x84C0);
	glPixelStorei(0x0CF5 /*UNPACK_ALIGNMENT*/, 2);
	tex_vram = gl_textura(1024, 512, 0x1908 /*RGBA*/, 0x1401, paso32);
	tex_fuente = gl_textura(1024, 512, 0x190A /*LUMINANCE_ALPHA*/, 0x1401, paso32);
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(0x8D40, fbo);
	glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex_vram, 0);
	if (glCheckFramebufferStatus(0x8D40) != 0x8CD5) port_gl_error("no se puede dibujar en textura");
	tex_copia = gl_textura(1024, 512, 0x1908, 0x1401, NULL);
	static const char *const atr_c[] = { "pos", "uv" };
	prog_copia = gl_programa(
		"attribute vec2 pos; attribute vec2 uv; varying vec2 v;\n"
		"void main(){ v = uv; gl_Position = vec4(pos.x/512.0 - 1.0, pos.y/256.0 - 1.0, 0.0, 1.0); }\n",
		"precision mediump float; uniform sampler2D img; varying vec2 v;\n"
		"void main(){ gl_FragColor = texture2D(img, v); }\n",
		atr_c, 2, error, sizeof(error));
	if (!prog_copia) port_gl_error(error);
	n_vert = 0;
	memset(sucio, 0, sizeof(sucio));
}

static void gl_destruir(void)
{
	if (!prog) return;
	port_gl_activar();
	glDeleteFramebuffers(1, &fbo);
	glDeleteTextures(1, &tex_vram);
	glDeleteTextures(1, &tex_fuente);
	glDeleteProgram(prog);
	glDeleteTextures(1, &tex_copia);
	glDeleteProgram(prog_copia);
	tex_copia = prog_copia = 0;
	free(lote); free(paso16); free(paso32);
	lote = NULL; paso16 = NULL; paso32 = NULL;
	prog = fbo = tex_vram = tex_fuente = 0;
	n_vert = 0;
}

/* ---------- Lote de triangulos ---------- */

static void gl_estado(void)
{
	glBindFramebuffer(0x8D40, fbo);
	glViewport(0, 0, 1024, 512);
	glDisable(0x0BD0 /*DITHER*/);
	glDisable(0x0BE2 /*BLEND*/);
	glEnable(0x0C11 /*SCISSOR_TEST*/);
}

static void vaciar(void)
{
	if (!n_vert) return;
	gl_estado();
	glScissor(tijera[0], tijera[1], tijera[2] - tijera[0], tijera[3] - tijera[1]);
	glUseProgram(prog);
	glActiveTexture(0x84C0);
	glBindTexture(0x0DE1, tex_fuente);
	for (GLui i = 0; i < 6; i++) glEnableVertexAttribArray(i);
	const int s = sizeof(GVert);
	glVertexAttribPointer(0, 2, 0x1402 /*SHORT*/, 0, s, &lote->x);
	glVertexAttribPointer(1, 2, 0x1406 /*FLOAT*/, 0, s, &lote->u);
	glVertexAttribPointer(2, 4, 0x1401 /*UBYTE*/, 1, s, &lote->r);
	glVertexAttribPointer(3, 4, 0x1402, 0, s, &lote->px);
	glVertexAttribPointer(4, 4, 0x1401, 0, s, &lote->wx);
	glVertexAttribPointer(5, 4, 0x1401, 0, s, &lote->modo);
	glDrawArrays(4 /*TRIANGLES*/, 0, n_vert);
	n_vert = 0;
	cont_lotes++;
}

/* ---------- Mosaicos ---------- */

static inline Uint32 columnas(int x0, int x1)      /* mosaicos que toca [x0,x1) */
{
	int a = x0 / MOS_AN, b = (x1 - 1) / MOS_AN;
	return (0xFFFFFFFFu >> (31 - (b - a))) << a;
}

static inline void marcar(int x0, int y0, int x1, int y1)
{
	if (x0 >= x1 || y0 >= y1) return;
	Uint32 m = columnas(x0, x1);
	for (int f = y0 / MOS_AL; f <= (y1 - 1) / MOS_AL; f++) sucio[f] |= m;
}

/* los mosaicos cubiertos del todo por [x0,x1)x[y0,y1) quedan limpios */
static void limpiar_cubiertos(int x0, int y0, int x1, int y1)
{
	int cx0 = (x0 + MOS_AN - 1) / MOS_AN * MOS_AN, cx1 = x1 / MOS_AN * MOS_AN;
	if (cx0 >= cx1) return;
	Uint32 m = columnas(cx0, cx1);
	for (int f = (y0 + MOS_AL - 1) / MOS_AL; f < y1 / MOS_AL; f++) sucio[f] &= ~m;
}

/* ---------- CPU <-> GPU ---------- */

static const Uint8 sube5[32] = {
	0, 8, 16, 25, 33, 41, 49, 58, 66, 74, 82, 90, 99, 107, 115, 123,
	132, 140, 148, 156, 165, 173, 181, 189, 197, 206, 214, 222, 230, 239, 247, 255
};

/* copia la VRAM de la CPU a la textura fuente */
static void a_fuente(int x, int y, int an, int al)
{
	for (int f = 0; f < al; f++)
		memcpy(paso16 + f * an, FrameBuffer + FRAME_OFFSET(x, y + f), an * 2);
	glActiveTexture(0x84C0);
	glBindTexture(0x0DE1, tex_fuente);
	glTexSubImage2D(0x0DE1, 0, x, y, an, al, 0x190A, 0x1401, paso16);
}

/* un rectangulo de la VRAM de la CPU (ya dentro de 1024x512) pasa a la GPU */
static void subir(int x, int y, int an, int al)
{
	if (an <= 0 || al <= 0) return;
	vaciar();
	a_fuente(x, y, an, al);
	Uint8 *d = paso32;
	for (int f = 0; f < al; f++) {
		const Uint16 *s = FrameBuffer + FRAME_OFFSET(x, y + f);
		for (int i = 0; i < an; i++, d += 4) {
			Uint16 c = s[i];
			d[0] = sube5[c & 31];
			d[1] = sube5[(c >> 5) & 31];
			d[2] = sube5[(c >> 10) & 31];
			d[3] = (c & 0x8000) ? 255 : 0;
		}
	}
	glBindTexture(0x0DE1, tex_vram);
	glTexSubImage2D(0x0DE1, 0, x, y, an, al, 0x1908, 0x1401, paso32);
	limpiar_cubiertos(x, y, x + an, y + al);
	cont_subidas++;
}

/* igual, pero el ancho puede salirse de 1024 (sigue en la linea de abajo) */
static void subir_envuelto(int x, int y, int an, int al)
{
	if (y + al > 512) al = 512 - y;
	if (an > 1024) an = 1024;
	if (x + an <= 1024) { subir(x, y, an, al); return; }
	subir(x, y, 1024 - x, al);
	int resto = x + an - 1024;
	if (resto > 1024) resto = 1024;
	subir(0, y + 1, resto, y + 1 + al > 512 ? 511 - y : al);
}

/* trae de la GPU lo que haga falta para que la CPU tenga bien ese rectangulo */
static void traer(int x0, int y0, int x1, int y1)
{
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > 1024) x1 = 1024;
	if (y1 > 512) y1 = 512;
	if (x0 >= x1 || y0 >= y1) return;

	Uint32 m = columnas(x0, x1), hay = 0;
	int f0 = -1, f1 = -1;
	for (int f = y0 / MOS_AL; f <= (y1 - 1) / MOS_AL; f++)
		if (sucio[f] & m) { if (f0 < 0) f0 = f; f1 = f; hay |= sucio[f] & m; }
	if (!hay) return;

	int c0 = __builtin_ctz(hay), c1 = 31 - __builtin_clz(hay);
	int x = c0 * MOS_AN, an = (c1 - c0 + 1) * MOS_AN;
	int y = f0 * MOS_AL, al = (f1 - f0 + 1) * MOS_AL;
	/* se anota lo que se PIDIO (no los mosaicos que se leen) */
	cont_motivo[motivo]++;
	ult_rect[motivo][0] = x0; ult_rect[motivo][1] = y0;
	ult_rect[motivo][2] = x1 - x0; ult_rect[motivo][3] = y1 - y0;
	unsigned t0 = reloj_us();
	vaciar();
	glBindFramebuffer(0x8D40, fbo);
	glReadPixels(x, y, an, al, 0x1908, 0x1401, paso32);
	const Uint8 *s = paso32;
	for (int f = 0; f < al; f++) {
		Uint16 *d = FrameBuffer + FRAME_OFFSET(x, y + f);
		for (int i = 0; i < an; i++, s += 4)
			d[i] = (s[0] >> 3) | ((s[1] >> 3) << 5) | ((s[2] >> 3) << 10) | ((s[3] & 0x80) << 8);
	}
	a_fuente(x, y, an, al);
	Uint32 limpio = columnas(x, x + an);
	for (int f = f0; f <= f1; f++) sucio[f] &= ~limpio;
	cont_lecturas++;
	us_lecturas += reloj_us() - t0;
}

/* la GPU tiene algo mas nuevo que la CPU en ese rectangulo? */
static int hay_sucio(int x0, int y0, int x1, int y1)
{
	if (x1 > 1024) x1 = 1024;
	if (y1 > 512) y1 = 512;
	if (x0 >= x1 || y0 >= y1) return 0;
	Uint32 m = columnas(x0, x1);
	for (int f = y0 / MOS_AL; f <= (y1 - 1) / MOS_AL; f++)
		if (sucio[f] & m) return 1;
	return 0;
}

/* copia un rectangulo sin pasar por la CPU (sin tener que esperar a la GPU).
   No puede salirse de la VRAM. */
static void copiar_en_gpu(int x0, int y0, int x1, int y1, int an, int al)
{
	vaciar();
	gl_estado();
	glActiveTexture(0x84C0);
	glBindTexture(0x0DE1, tex_copia);
	glCopyTexSubImage2D(0x0DE1, 0, 0, 0, x0, y0, an, al);
	glScissor(x1, y1, an, al);
	glUseProgram(prog_copia);
	for (GLui i = 2; i < 8; i++) glDisableVertexAttribArray(i);
	glEnableVertexAttribArray(0);
	glEnableVertexAttribArray(1);
	const float ax = x1, ay = y1, bx = x1 + an, by = y1 + al;
	const float u = an / 1024.0f, v = al / 512.0f;
	const float p[12] = { ax, ay,  bx, ay,  ax, by,  bx, ay,  bx, by,  ax, by };
	const float t[12] = { 0, 0,  u, 0,  0, v,  u, 0,  u, v,  0, v };
	glVertexAttribPointer(0, 2, 0x1406, 0, 0, p);
	glVertexAttribPointer(1, 2, 0x1406, 0, 0, t);
	glDrawArrays(4, 0, 6);
	marcar(x1, y1, x1 + an, y1 + al);
	cont_copias++;
}

static void rellenar(int x, int y, int an, int al, Uint16 c)
{
	if (an <= 0 || al <= 0) return;
	vaciar();
	gl_estado();
	glScissor(x, y, an, al);
	glClearColor((c & 31) / 31.0f, ((c >> 5) & 31) / 31.0f, ((c >> 10) & 31) / 31.0f, 0.0f);
	glClear(0x4000);
	marcar(x, y, x + an, y + al);
}

/* ---------- Primitivas ---------- */

struct Punto { int x, y, u, v; Uint8 r, g, b; };

static struct {
	Uint8 modo, crudo, mezcla, mascara;
	short px, py, cx, cy;
	Uint8 wx, wy, ox, oy;
} est;

/* prepara el lote para el area de dibujo actual; 0 = no se ve nada */
static int preparar_area(void)
{
	int x0 = DrawingArea[0], y0 = DrawingArea[1];
	int x1 = DrawingArea[2] > 1024 ? 1024 : DrawingArea[2];
	int y1 = DrawingArea[3] > 512 ? 512 : DrawingArea[3];
	if (x0 >= x1 || y0 >= y1) return 0;
	if (x0 != tijera[0] || y0 != tijera[1] || x1 != tijera[2] || y1 != tijera[3]) {
		vaciar();
		tijera[0] = x0; tijera[1] = y0; tijera[2] = x1; tijera[3] = y1;
	}
	if (n_vert > MAX_VERT - 6) vaciar();
	return 1;
}

static void estado_liso(Uint32 cmd, int crudo)
{
	est.modo = 0;
	est.crudo = crudo;
	est.mezcla = (cmd & 0x02000000) ? 1 + ((GPU_gp1 >> 5) & 3) : 0;
	est.mascara = (Masking ? 2 : 0) | ((PixelMSB & 0x8000) ? 1 : 0);
	est.px = est.py = est.cx = est.cy = 0;
	est.wx = est.wy = est.ox = est.oy = 0;
}

static void estado_textura(Uint32 cmd, Uint16 clut)
{
	estado_liso(cmd, (cmd >> 24) & 1);
	int tp = (GPU_gp1 >> 7) & 3;
	if (tp > 2) tp = 2;
	est.modo = tp + 1;
	est.px = (GPU_gp1 & 0x0F) << 6;
	est.py = (GPU_gp1 & 0x10) << 4;
	est.cx = (clut & 0x3F) << 4;
	est.cy = (clut >> 6) & 0x1FF;
	est.wx = TextureWindow[2];
	est.wy = TextureWindow[3];
	est.ox = TextureWindow[0];
	est.oy = TextureWindow[1];
}

/* si la textura o la paleta las dibujo la GPU, hay que traerlas antes */
static void revisar_textura(int u0, int v0, int u1, int v1)
{
	if (est.wx != 255)      { u0 = est.ox; u1 = est.ox + est.wx; }
	else if (u1 > 255)      { u0 = 0; u1 = 255; }
	if (est.wy != 255)      { v0 = est.oy; v1 = est.oy + est.wy; }
	else if (v1 > 255)      { v0 = 0; v1 = 255; }
	int corre = est.modo == 1 ? 2 : est.modo == 2 ? 1 : 0;
	int x0 = est.px + (u0 >> corre), x1 = est.px + (u1 >> corre) + 1;
	motivo = M_TEXTURA;
	/* Si hay que leer la GPU, traer de una vez toda la pagina de textura. Hay
	   efectos (transiciones) que usan el cuadro dibujado en cientos de trocitos:
	   leer uno por uno detenia el emulador medio segundo y cortaba el audio. */
	if (hay_sucio(x0, est.py + v0, x1, est.py + v1 + 1))
		traer(est.px, est.py, est.px + (64 << (est.modo - 1)), est.py + 256);
	traer(x0, est.py + v0, x1, est.py + v1 + 1);
	if (x1 > 1024) traer(0, est.py + v0, x1 - 1024, est.py + v1 + 1);
	motivo = M_PALETA;
	if (est.modo < 3)
		traer(est.cx, est.cy, est.cx + (est.modo == 1 ? 16 : 256), est.cy + 1);
	motivo = M_GUARDAR;
}

static inline void vertice(const Punto &p, float du, float dv)
{
	GVert &v = lote[n_vert++];
	v.x = p.x; v.y = p.y;
	v.u = p.u + du; v.v = p.v + dv;
	v.r = p.r; v.g = p.g; v.b = p.b; v.a = 255;
	v.px = est.px; v.py = est.py; v.cx = est.cx; v.cy = est.cy;
	v.wx = est.wx; v.wy = est.wy; v.ox = est.ox; v.oy = est.oy;
	v.modo = est.modo; v.crudo = est.crudo; v.mezcla = est.mezcla; v.mascara = est.mascara;
}

static inline int menor3(int a, int b, int c) { return a < b ? (a < c ? a : c) : (b < c ? b : c); }
static inline int mayor3(int a, int b, int c) { return a > b ? (a > c ? a : c) : (b > c ? b : c); }

static void marcar_area(int x0, int y0, int x1, int y1)
{
	if (x0 < tijera[0]) x0 = tijera[0];
	if (y0 < tijera[1]) y0 = tijera[1];
	if (x1 > tijera[2]) x1 = tijera[2];
	if (y1 > tijera[3]) y1 = tijera[3];
	marcar(x0, y0, x1, y1);
}

static void triangulo(const Punto &a, const Punto &b, const Punto &c)
{
	int x0 = menor3(a.x, b.x, c.x), x1 = mayor3(a.x, b.x, c.x);
	int y0 = menor3(a.y, b.y, c.y), y1 = mayor3(a.y, b.y, c.y);
	if (est.modo)
		revisar_textura(menor3(a.u, b.u, c.u), menor3(a.v, b.v, c.v),
		                mayor3(a.u, b.u, c.u), mayor3(a.v, b.v, c.v));
	if (!preparar_area()) return;
	/* gpu_drhell redondea u,v (+0.5), y hay que quitar lo que avanzan en el
	   corrimiento de los vertices, para leer el mismo texel */
	float du = 0, dv = 0;
	int det = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
	if (est.modo && det) {
		float inv = 1.0f / det;
		float ux = ((b.u - a.u) * (c.y - a.y) - (c.u - a.u) * (b.y - a.y)) * inv;
		float uy = ((c.u - a.u) * (b.x - a.x) - (b.u - a.u) * (c.x - a.x)) * inv;
		float vx = ((b.v - a.v) * (c.y - a.y) - (c.v - a.v) * (b.y - a.y)) * inv;
		float vy = ((c.v - a.v) * (b.x - a.x) - (b.v - a.v) * (c.x - a.x)) * inv;
		du = 0.5f - (ux * 0.0625f + uy * 0.03125f);
		dv = 0.5f - (vx * 0.0625f + vy * 0.03125f);
	}
	vertice(a, du, dv); vertice(b, du, dv); vertice(c, du, dv);
	marcar_area(x0, y0, x1 + 1, y1 + 1);
}

/* rectangulo en pantalla; u,v avanzan un texel por pixel */
static void rectangulo(int x, int y, int an, int al, int u, int v, Uint8 r, Uint8 g, Uint8 b)
{
	if (an <= 0 || al <= 0) return;
	if (est.modo) revisar_textura(u, v, u + an - 1, v + al - 1);
	if (!preparar_area()) return;
	/* recortar para que las coordenadas quepan en 16 bits */
	if (x < tijera[0]) { an -= tijera[0] - x; u += tijera[0] - x; x = tijera[0]; }
	if (y < tijera[1]) { al -= tijera[1] - y; v += tijera[1] - y; y = tijera[1]; }
	if (x + an > tijera[2]) an = tijera[2] - x;
	if (y + al > tijera[3]) al = tijera[3] - y;
	if (an <= 0 || al <= 0) return;
	Punto p[4] = {
		{ x, y, u, v, r, g, b },            { x + an, y, u + an, v, r, g, b },
		{ x, y + al, u, v + al, r, g, b },  { x + an, y + al, u + an, v + al, r, g, b }
	};
	vertice(p[0], 0, 0); vertice(p[1], 0, 0); vertice(p[2], 0, 0);
	vertice(p[1], 0, 0); vertice(p[3], 0, 0); vertice(p[2], 0, 0);
	marcar_area(x, y, x + an, y + al);
}

#define FUERA(c) ((Uint32)((c) + 1024) > 2047u)

/* poligonos de 3 o 4 puntos (0x20-0x3F) */
static void poligono(void)
{
	Uint32 cmd = PacketBuffer.U4[0];
	int tex = cmd & 0x04000000, suave = cmd & 0x10000000, cuatro = cmd & 0x08000000;
	int salto = 1 + (tex ? 1 : 0) + (suave ? 1 : 0);
	Punto p[4];
	int fuera[4];

	if (tex) {
		Uint16 tpage = PacketBuffer.U4[2 + salto] >> 16;
		GPU_gp1 = (GPU_gp1 & ~0x1FF) | (tpage & 0x1FF);
		estado_textura(cmd, PacketBuffer.U4[2] >> 16);
		if (suave) est.crudo = (cmd >> 24) & 1;
	} else {
		estado_liso(cmd, suave ? 0 : 1);
	}
	for (int i = 0; i < (cuatro ? 4 : 3); i++) {
		int xy = 1 + salto * i;
		int rx = (Sint16)PacketBuffer.U4[xy], ry = (Sint16)(PacketBuffer.U4[xy] >> 16);
		fuera[i] = FUERA(rx) || FUERA(ry);
		p[i].x = rx + DrawingOffset[0];
		p[i].y = ry + DrawingOffset[1];
		Uint32 c = suave ? PacketBuffer.U4[salto * i] : cmd;
		p[i].r = c; p[i].g = c >> 8; p[i].b = c >> 16;
		p[i].u = p[i].v = 0;
		if (tex) {
			Uint32 t = PacketBuffer.U4[2 + salto * i];
			p[i].u = t & 0xFF;
			p[i].v = (t >> 8) & 0xFF;
		}
	}
	updateLace = 1;
	if (!(fuera[0] || fuera[1] || fuera[2])) triangulo(p[0], p[1], p[2]);
	if (cuatro && !(fuera[3] || fuera[1] || fuera[2])) triangulo(p[3], p[1], p[2]);
}

/* rectangulos y sprites (0x60-0x7F); an,al ya resueltos */
static void cuadro(int an, int al)
{
	Uint32 cmd = PacketBuffer.U4[0];
	int tex = cmd & 0x04000000;
	int x = PacketBuffer.S2[2] + DrawingOffset[0];
	int y = PacketBuffer.S2[3] + DrawingOffset[1];
	int u = 0, v = 0;
	if (tex) {
		estado_textura(cmd, PacketBuffer.U4[2] >> 16);
		u = PacketBuffer.U1[8];
		v = PacketBuffer.U1[9];
	} else {
		estado_liso(cmd, 1);
	}
	updateLace = 1;
	rectangulo(x, y, an, al, u, v, cmd, cmd >> 8, cmd >> 16);
}

/* lineas: los mismos pixeles que gpu_drhell, uno por cuadrito */
static void pixel_linea(int x, int y, int r, int g, int b)
{
	if (x < DrawingArea[0] || x >= DrawingArea[2] || y < DrawingArea[1] || y >= DrawingArea[3]) return;
	rectangulo(x, y, 1, 1, 0, 0, r >> 10, g >> 10, b >> 10);
}

static void linea_psx(int suave)
{
	Uint32 cmd = PacketBuffer.U4[0];
	int i1 = suave ? 3 : 2;
	int x0 = PacketBuffer.S2[2], y0 = PacketBuffer.S2[3];
	int x1 = PacketBuffer.S2[i1 * 2], y1 = PacketBuffer.S2[i1 * 2 + 1];
	Uint32 c1 = suave ? PacketBuffer.U4[2] : cmd;
	if (FUERA(x0) || FUERA(x1) || FUERA(y0) || FUERA(y1)) return;
	estado_liso(cmd, suave ? 0 : 1);
	updateLace = 1;

	x0 += DrawingOffset[0]; x1 += DrawingOffset[0];
	y0 += DrawingOffset[1]; y1 += DrawingOffset[1];
	int dx = abs(x1 - x0), dy = abs(y1 - y0), n = dx > dy ? dx : dy;
	int a[3] = { (int)(cmd & 255), (int)((cmd >> 8) & 255), (int)((cmd >> 16) & 255) };
	int b[3] = { (int)(c1 & 255), (int)((c1 >> 8) & 255), (int)((c1 >> 16) & 255) };
	if ((dx > dy) ? (x0 > x1) : (y0 > y1)) {
		int t = x0; x0 = x1; x1 = t;
		t = y0; y0 = y1; y1 = t;
		for (int i = 0; i < 3; i++) { t = a[i]; a[i] = b[i]; b[i] = t; }
	}
	int paso_c[3];
	for (int i = 0; i < 3; i++) { paso_c[i] = n ? ((b[i] - a[i]) << 10) / n : 0; a[i] <<= 10; }
	if (!n) { pixel_linea(x0, y0, a[0], a[1], a[2]); return; }

	int fijo = (dx > dy ? y0 : x0) << 10;
	int inc = ((dx > dy ? y1 - y0 : x1 - x0) << 10) / n;
	for (int i = 0; i < n; i++) {
		if (dx > dy) pixel_linea(x0 + i, fijo >> 10, a[0], a[1], a[2]);
		else         pixel_linea(fijo >> 10, y0 + i, a[0], a[1], a[2]);
		fijo += inc;
		for (int k = 0; k < 3; k++) a[k] += paso_c[k];
	}
}
