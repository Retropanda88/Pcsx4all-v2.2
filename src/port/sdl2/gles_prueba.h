/* Prueba de lo que puede hacer la GPU con OpenGL ES 2.0.
   Carga las funciones con SDL_GL_GetProcAddress: no hay que tocar el Makefile.
   Escribe gles.log; para repetirla, borrar ese archivo. */
#ifndef GLES_PRUEBA_H
#define GLES_PRUEBA_H
#include <SDL2/SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef unsigned int GLen; typedef unsigned int GLui; typedef int GLi; typedef unsigned char GLub;

#define GL_FUNCIONES \
 F(const GLub*, GetString, (GLen)) \
 F(GLen, GetError, (void)) \
 F(void, GetIntegerv, (GLen, GLi*)) \
 F(void, GetShaderPrecisionFormat, (GLen, GLen, GLi*, GLi*)) \
 F(void, GenTextures, (GLi, GLui*)) \
 F(void, BindTexture, (GLen, GLui)) \
 F(void, ActiveTexture, (GLen)) \
 F(void, TexParameteri, (GLen, GLen, GLi)) \
 F(void, PixelStorei, (GLen, GLi)) \
 F(void, TexImage2D, (GLen, GLi, GLi, GLi, GLi, GLi, GLen, GLen, const void*)) \
 F(void, TexSubImage2D, (GLen, GLi, GLi, GLi, GLi, GLi, GLen, GLen, const void*)) \
 F(void, GenFramebuffers, (GLi, GLui*)) \
 F(void, BindFramebuffer, (GLen, GLui)) \
 F(void, FramebufferTexture2D, (GLen, GLen, GLen, GLui, GLi)) \
 F(GLen, CheckFramebufferStatus, (GLen)) \
 F(GLui, CreateShader, (GLen)) \
 F(void, ShaderSource, (GLui, GLi, const char* const*, const GLi*)) \
 F(void, CompileShader, (GLui)) \
 F(void, GetShaderiv, (GLui, GLen, GLi*)) \
 F(void, GetShaderInfoLog, (GLui, GLi, GLi*, char*)) \
 F(GLui, CreateProgram, (void)) \
 F(void, AttachShader, (GLui, GLui)) \
 F(void, BindAttribLocation, (GLui, GLui, const char*)) \
 F(void, LinkProgram, (GLui)) \
 F(void, GetProgramiv, (GLui, GLen, GLi*)) \
 F(void, UseProgram, (GLui)) \
 F(GLi, GetUniformLocation, (GLui, const char*)) \
 F(void, Uniform1i, (GLi, GLi)) \
 F(void, EnableVertexAttribArray, (GLui)) \
 F(void, VertexAttribPointer, (GLui, GLi, GLen, GLub, GLi, const void*)) \
 F(void, Viewport, (GLi, GLi, GLi, GLi)) \
 F(void, ClearColor, (float, float, float, float)) \
 F(void, Clear, (GLen)) \
 F(void, DrawArrays, (GLen, GLi, GLi)) \
 F(void, ReadPixels, (GLi, GLi, GLi, GLi, GLen, GLen, void*)) \
 F(void, Finish, (void))

#define F(r, n, a) static r (*gl##n) a = 0;
GL_FUNCIONES
#undef F

static double gl_ms(Uint64 desde)
{
	return (double)(SDL_GetPerformanceCounter() - desde) * 1000.0 / SDL_GetPerformanceFrequency();
}

static void gl_linea(const char *fmt, const char *a, double b)
{
	FILE *f = fopen("gles.log", "a");      /* se cierra cada vez: si truena, queda escrito */
	if (!f) return;
	fprintf(f, fmt, a, b);
	fputc('\n', f);
	fclose(f);
}
static void gl_texto(const char *a, const char *b)
{
	FILE *f = fopen("gles.log", "a");
	if (!f) return;
	fprintf(f, "%s: %s\n", a, b ? b : "?");
	fclose(f);
}
static void gl_numero(const char *a, double b) { gl_linea("%s: %.2f", a, b); }

/* textura de 4 bits con paleta, igual que en la PS1 */
static const char *gl_vs =
	"attribute vec2 pos; attribute vec2 uv; attribute vec4 pag;\n"
	"varying vec2 v_uv; varying vec4 v_pag;\n"
	"void main(){ v_uv = uv; v_pag = pag;\n"
	"  gl_Position = vec4(pos.x/512.0 - 1.0, pos.y/256.0 - 1.0, 0.0, 1.0); }\n";
static const char *gl_fs =
	"#ifdef GL_FRAGMENT_PRECISION_HIGH\n"
	"precision highp float;\n"
	"#else\n"
	"precision mediump float;\n"
	"#endif\n"
	"uniform sampler2D vram; varying vec2 v_uv; varying vec4 v_pag;\n"
	"float palabra(float x, float y){\n"
	"  vec4 t = texture2D(vram, vec2((x+0.5)/1024.0, (y+0.5)/512.0));\n"
	"  return floor(t.r*255.0+0.5) + floor(t.a*255.0+0.5)*256.0; }\n"
	"void main(){\n"
	"  vec2 p = floor(v_uv);\n"
	"  float w = palabra(v_pag.x + floor(p.x/4.0), v_pag.y + p.y);\n"
	"  float d = mod(p.x, 4.0);\n"
	"  float div = d < 0.5 ? 1.0 : d < 1.5 ? 16.0 : d < 2.5 ? 256.0 : 4096.0;\n"
	"  float i = mod(floor(w/div), 16.0);\n"
	"  float c = palabra(v_pag.z + i, v_pag.w);\n"
	"  if (c < 0.5) discard;\n"
	"  gl_FragColor = vec4(mod(c,32.0)/31.0, mod(floor(c/32.0),32.0)/31.0,\n"
	"                      mod(floor(c/1024.0),32.0)/31.0, floor(c/32768.0)); }\n";

struct GlVert { short x, y; unsigned char u, v, r0, r1; short px, py, cx, cy; };

static GLui gl_shader(GLen tipo, const char *codigo)
{
	GLui s = glCreateShader(tipo);
	GLi ok = 0;
	glShaderSource(s, 1, &codigo, 0);
	glCompileShader(s);
	glGetShaderiv(s, 0x8B81 /*COMPILE_STATUS*/, &ok);
	if (!ok) {
		char log[600] = "";
		glGetShaderInfoLog(s, sizeof(log), 0, log);
		gl_texto("ERROR de shader", log);
		return 0;
	}
	return s;
}

static void gl_medir(void)
{
	gl_texto("GPU", (const char *)glGetString(0x1F01));
	gl_texto("fabricante", (const char *)glGetString(0x1F00));
	gl_texto("version", (const char *)glGetString(0x1F02));
	GLi n = 0, rango[2] = { 0, 0 }, prec = 0;
	glGetIntegerv(0x0D33 /*MAX_TEXTURE_SIZE*/, &n);
	gl_numero("textura maxima", n);
	glGetShaderPrecisionFormat(0x8B30, 0x8DF2 /*HIGH_FLOAT*/, rango, &prec);
	gl_numero("precision highp en fragmentos (bits)", prec);
	const char *ext = (const char *)glGetString(0x1F03);
	static const char *const interesan[] = {
		"GL_EXT_shader_framebuffer_fetch", "GL_ARM_shader_framebuffer_fetch",
		"GL_NV_shader_framebuffer_fetch", "GL_EXT_blend_minmax", "GL_EXT_unpack_subimage" };
	for (unsigned i = 0; i < sizeof(interesan) / sizeof(interesan[0]); i++)
		gl_texto(interesan[i], ext && strstr(ext, interesan[i]) ? "si" : "no");

	/* memoria de video simulada: 1024x512 palabras de 16 bits */
	static unsigned short vram[1024 * 512];
	for (int i = 0; i < 1024 * 512; i++) vram[i] = (unsigned short)(i * 2654435761u >> 11) | 1;
	for (int i = 0; i < 16; i++) vram[500 * 1024 + i] = (unsigned short)(i * 2114 + 1);
	vram[256 * 1024 + 512] = 0x7654;               /* 4 texeles conocidos */

	GLui tex[2], fbo, prog;
	glGenTextures(2, tex);
	glPixelStorei(0x0CF5 /*UNPACK_ALIGNMENT*/, 2);
	for (int i = 0; i < 2; i++) {
		glBindTexture(0x0DE1, tex[i]);
		glTexParameteri(0x0DE1, 0x2801, 0x2600);    /* NEAREST */
		glTexParameteri(0x0DE1, 0x2800, 0x2600);
		glTexParameteri(0x0DE1, 0x2802, 0x812F);    /* CLAMP */
		glTexParameteri(0x0DE1, 0x2803, 0x812F);
		if (i == 0) glTexImage2D(0x0DE1, 0, 0x190A, 1024, 512, 0, 0x190A, 0x1401, vram); /* LUMINANCE_ALPHA */
		else        glTexImage2D(0x0DE1, 0, 0x1908, 1024, 512, 0, 0x1908, 0x1401, 0);    /* RGBA */
	}
	glGenFramebuffers(1, &fbo);
	glBindFramebuffer(0x8D40, fbo);
	glFramebufferTexture2D(0x8D40, 0x8CE0, 0x0DE1, tex[1], 0);
	if (glCheckFramebufferStatus(0x8D40) != 0x8CD5) { gl_texto("ERROR", "no se puede dibujar en textura"); return; }

	GLui vs = gl_shader(0x8B31, gl_vs), fs = gl_shader(0x8B30, gl_fs);
	if (!vs || !fs) return;
	prog = glCreateProgram();
	glAttachShader(prog, vs);
	glAttachShader(prog, fs);
	glBindAttribLocation(prog, 0, "pos");
	glBindAttribLocation(prog, 1, "uv");
	glBindAttribLocation(prog, 2, "pag");
	glLinkProgram(prog);
	GLi ok = 0;
	glGetProgramiv(prog, 0x8B82, &ok);
	if (!ok) { gl_texto("ERROR", "no se pudo enlazar el shader"); return; }
	glUseProgram(prog);
	glActiveTexture(0x84C0);
	glBindTexture(0x0DE1, tex[0]);
	glUniform1i(glGetUniformLocation(prog, "vram"), 0);
	glViewport(0, 0, 1024, 512);

	/* un cuadro pesado: fondo de 320x240 en 2 capas y 1500 triangulos */
	static GlVert v[12 + 4500];
	int nv = 0;
	for (int capa = 0; capa < 2; capa++) {
		static const short q[6][2] = { {0,0},{320,0},{0,240},{320,0},{320,240},{0,240} };
		for (int k = 0; k < 6; k++, nv++) {
			GlVert &a = v[nv];
			a.x = q[k][0]; a.y = q[k][1];
			a.u = q[k][0] ? 255 : 0; a.v = q[k][1] ? 239 : 0;
			a.px = 512; a.py = 0; a.cx = 0; a.cy = 500;
		}
	}
	srand(1);
	for (int t = 0; t < 1500; t++) {
		int x = rand() % 296, y = rand() % 216;
		for (int k = 0; k < 3; k++, nv++) {
			GlVert &a = v[nv];
			a.x = x + (k == 1 ? 24 : 0); a.y = y + (k == 2 ? 24 : 0);
			a.u = k == 1 ? 63 : 0; a.v = k == 2 ? 63 : 0;
			a.px = 640; a.py = 0; a.cx = 0; a.cy = 500;
		}
	}
	for (GLui i = 0; i < 3; i++) glEnableVertexAttribArray(i);
	glVertexAttribPointer(0, 2, 0x1402 /*SHORT*/, 0, sizeof(GlVert), &v[0].x);
	glVertexAttribPointer(1, 2, 0x1401 /*UBYTE*/, 0, sizeof(GlVert), &v[0].u);
	glVertexAttribPointer(2, 4, 0x1402, 0, sizeof(GlVert), &v[0].px);

	/* comprobar que la paleta sale exacta: los 4 texeles de 0x7654 */
	GlVert q[6];
	static const short e[6][2] = { {0,300},{4,300},{0,301},{4,300},{4,301},{0,301} };
	for (int k = 0; k < 6; k++) {
		q[k].x = e[k][0]; q[k].y = e[k][1];
		q[k].u = e[k][0]; q[k].v = e[k][1] - 300;
		q[k].px = 512; q[k].py = 256; q[k].cx = 0; q[k].cy = 500;
	}
	glVertexAttribPointer(0, 2, 0x1402, 0, sizeof(GlVert), &q[0].x);
	glVertexAttribPointer(1, 2, 0x1401, 0, sizeof(GlVert), &q[0].u);
	glVertexAttribPointer(2, 4, 0x1402, 0, sizeof(GlVert), &q[0].px);
	glDrawArrays(4, 0, 6);
	GLub pix[16];
	glReadPixels(0, 300, 4, 1, 0x1908, 0x1401, pix);
	int bien = 0;
	for (int i = 0; i < 4; i++) {
		int c = vram[500 * 1024 + 4 + i];          /* indices 4,5,6,7 */
		if (abs(pix[i*4] - (c & 31) * 255 / 31) <= 1 &&
		    abs(pix[i*4+1] - ((c >> 5) & 31) * 255 / 31) <= 1 &&
		    abs(pix[i*4+2] - ((c >> 10) & 31) * 255 / 31) <= 1) bien++;
	}
	gl_numero("paleta exacta (de 4)", bien);

	glVertexAttribPointer(0, 2, 0x1402, 0, sizeof(GlVert), &v[0].x);
	glVertexAttribPointer(1, 2, 0x1401, 0, sizeof(GlVert), &v[0].u);
	glVertexAttribPointer(2, 4, 0x1402, 0, sizeof(GlVert), &v[0].px);

	/* dibujar: lo que ocupa a la CPU (mandar) y lo que tarda la GPU */
	const int cuadros = 60;
	double mandar = 0;
	glFinish();
	Uint64 t0 = SDL_GetPerformanceCounter();
	for (int c = 0; c < cuadros; c++) {
		Uint64 t = SDL_GetPerformanceCounter();
		for (int lote = 0; lote < nv; lote += 90) /* ~50 llamadas por cuadro */
			glDrawArrays(4, lote, nv - lote < 90 ? nv - lote : 90);
		mandar += gl_ms(t);
		glFinish();
	}
	gl_numero("dibujar un cuadro, total ms", gl_ms(t0) / cuadros);
	gl_numero("de eso, la CPU mandando ms", mandar / cuadros);

	/* regresar la imagen a la CPU */
	static GLub leido[1024 * 512 * 4];
	double total = 0;
	for (int c = 0; c < 20; c++) {
		glDrawArrays(4, 0, nv);
		Uint64 t = SDL_GetPerformanceCounter();
		glReadPixels(0, 0, 320, 240, 0x1908, 0x1401, leido);
		total += gl_ms(t);
	}
	gl_numero("dibujar y leer 320x240, lectura ms", total / 20);
	t0 = SDL_GetPerformanceCounter();
	for (int c = 0; c < 5; c++) glReadPixels(0, 0, 1024, 512, 0x1908, 0x1401, leido);
	gl_numero("leer toda la VRAM ms", gl_ms(t0) / 5);

	/* subir texturas */
	glBindTexture(0x0DE1, tex[0]);
	t0 = SDL_GetPerformanceCounter();
	for (int c = 0; c < 50; c++) {
		glTexSubImage2D(0x0DE1, 0, 512, 0, 64, 256, 0x190A, 0x1401, vram);
		glDrawArrays(4, 0, 90);
	}
	glFinish();
	gl_numero("subir una textura y usarla ms", gl_ms(t0) / 50);
	gl_numero("error de OpenGL (0 = ninguno)", glGetError());
}

static void gles_prueba(SDL_Window *ventana)
{
	FILE *f = fopen("gles.log", "r");
	if (f) { fclose(f); return; }              /* ya se hizo */
	gl_texto("prueba", "OpenGL ES 2.0");

	SDL_Window *v_antes = SDL_GL_GetCurrentWindow();
	SDL_GLContext antes = SDL_GL_GetCurrentContext();
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
	SDL_GLContext ctx = SDL_GL_CreateContext(ventana);
	if (!ctx) { gl_texto("ERROR al crear el contexto", SDL_GetError()); return; }

	int faltan = 0;
#define F(r, n, a) gl##n = (r (*) a)SDL_GL_GetProcAddress("gl" #n); \
	if (!gl##n) { gl_texto("falta", "gl" #n); faltan++; }
	GL_FUNCIONES
#undef F
	if (!faltan) gl_medir();

	SDL_GL_MakeCurrent(v_antes ? v_antes : ventana, antes);   /* regresar a SDL_Renderer */
	SDL_GL_DeleteContext(ctx);
	gl_texto("fin", "ok");
}
#endif
