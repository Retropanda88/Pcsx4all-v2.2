/* Lo minimo de OpenGL ES 2.0, sin encabezados ni bibliotecas extra: las
   funciones se cargan con SDL_GL_GetProcAddress (lo hace port.cpp). */
#ifndef GL_MIN_H
#define GL_MIN_H

typedef unsigned int GLen; typedef unsigned int GLui; typedef int GLi; typedef unsigned char GLub;

#define GL_FUNCIONES \
 F(const GLub*, GetString, (GLen)) \
 F(GLen, GetError, (void)) \
 F(void, GenTextures, (GLi, GLui*)) \
 F(void, DeleteTextures, (GLi, const GLui*)) \
 F(void, BindTexture, (GLen, GLui)) \
 F(void, ActiveTexture, (GLen)) \
 F(void, TexParameteri, (GLen, GLen, GLi)) \
 F(void, PixelStorei, (GLen, GLi)) \
 F(void, TexImage2D, (GLen, GLi, GLi, GLi, GLi, GLi, GLen, GLen, const void*)) \
 F(void, TexSubImage2D, (GLen, GLi, GLi, GLi, GLi, GLi, GLen, GLen, const void*)) \
 F(void, GenFramebuffers, (GLi, GLui*)) \
 F(void, DeleteFramebuffers, (GLi, const GLui*)) \
 F(void, BindFramebuffer, (GLen, GLui)) \
 F(void, FramebufferTexture2D, (GLen, GLen, GLen, GLui, GLi)) \
 F(GLen, CheckFramebufferStatus, (GLen)) \
 F(GLui, CreateShader, (GLen)) \
 F(void, DeleteShader, (GLui)) \
 F(void, ShaderSource, (GLui, GLi, const char* const*, const GLi*)) \
 F(void, CompileShader, (GLui)) \
 F(void, GetShaderiv, (GLui, GLen, GLi*)) \
 F(void, GetShaderInfoLog, (GLui, GLi, GLi*, char*)) \
 F(GLui, CreateProgram, (void)) \
 F(void, DeleteProgram, (GLui)) \
 F(void, AttachShader, (GLui, GLui)) \
 F(void, BindAttribLocation, (GLui, GLui, const char*)) \
 F(void, LinkProgram, (GLui)) \
 F(void, GetProgramiv, (GLui, GLen, GLi*)) \
 F(void, UseProgram, (GLui)) \
 F(GLi, GetUniformLocation, (GLui, const char*)) \
 F(void, Uniform1i, (GLi, GLi)) \
 F(void, Uniform2f, (GLi, float, float)) \
 F(void, EnableVertexAttribArray, (GLui)) \
 F(void, DisableVertexAttribArray, (GLui)) \
 F(void, VertexAttribPointer, (GLui, GLi, GLen, GLub, GLi, const void*)) \
 F(void, Viewport, (GLi, GLi, GLi, GLi)) \
 F(void, Scissor, (GLi, GLi, GLi, GLi)) \
 F(void, Enable, (GLen)) \
 F(void, Disable, (GLen)) \
 F(void, BlendFunc, (GLen, GLen)) \
 F(void, ClearColor, (float, float, float, float)) \
 F(void, Clear, (GLen)) \
 F(void, DrawArrays, (GLen, GLi, GLi)) \
 F(void, CopyTexSubImage2D, (GLen, GLi, GLi, GLi, GLi, GLi, GLi, GLi)) \
 F(void, ReadPixels, (GLi, GLi, GLi, GLi, GLen, GLen, void*)) \
 F(void, Finish, (void))

/* Los punteros van dentro de un namespace: si se llamaran "glBindTexture" a
   secas, las bibliotecas del sistema que usan OpenGL llamarian a la variable
   en lugar de la funcion real, y la aplicacion se cierra. */
namespace punteros_gl {
#ifdef GL_MIN_DEFINIR
#define F(r, n, a) r (*gl##n) a = 0;
#else
#define F(r, n, a) extern r (*gl##n) a;
#endif
GL_FUNCIONES
#undef F
}
using namespace punteros_gl;

/* imagen que la GPU quiere en la pantalla: una parte de una textura */
struct PortImagen {
	GLui tex;
	float u0, v0, u1, v1;      /* parte de la textura */
	float arriba, alto;        /* franja vertical que ocupa dentro del 4:3 */
};

int  port_gl_activar(void);                    /* 0 = no se pudo */
void port_imagen_gpu(const PortImagen *img);   /* NULL = mostrar SCREEN */
void port_gl_error(const char *texto);         /* anota y cierra */

static inline GLui gl_programa(const char *vs, const char *fs,
                               const char *const *atributos, int n, char *error, int max)
{
	GLui s[2], p;
	const char *cod[2] = { vs, fs };
	GLi ok = 0;
	for (int i = 0; i < 2; i++) {
		s[i] = glCreateShader(i ? 0x8B30 /*FRAGMENT*/ : 0x8B31 /*VERTEX*/);
		glShaderSource(s[i], 1, &cod[i], 0);
		glCompileShader(s[i]);
		glGetShaderiv(s[i], 0x8B81 /*COMPILE_STATUS*/, &ok);
		if (!ok) { glGetShaderInfoLog(s[i], max, 0, error); return 0; }
	}
	p = glCreateProgram();
	for (int i = 0; i < 2; i++) glAttachShader(p, s[i]);
	for (int i = 0; i < n; i++) glBindAttribLocation(p, i, atributos[i]);
	glLinkProgram(p);
	for (int i = 0; i < 2; i++) glDeleteShader(s[i]);
	glGetProgramiv(p, 0x8B82 /*LINK_STATUS*/, &ok);
	if (!ok) { strncpy(error, "no se pudo enlazar el shader", max); return 0; }
	return p;
}

static inline GLui gl_textura(int an, int al, GLen formato, GLen tipo, const void *datos)
{
	GLui t = 0;
	glGenTextures(1, &t);
	glBindTexture(0x0DE1, t);
	glTexParameteri(0x0DE1, 0x2801, 0x2600);    /* NEAREST */
	glTexParameteri(0x0DE1, 0x2800, 0x2600);
	glTexParameteri(0x0DE1, 0x2802, 0x812F);    /* CLAMP */
	glTexParameteri(0x0DE1, 0x2803, 0x812F);
	glTexImage2D(0x0DE1, 0, formato, an, al, 0, formato, tipo, datos);
	return t;
}
#endif
