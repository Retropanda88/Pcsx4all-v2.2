/***********************************************************************
*  GPU de PS1 sobre OpenGL ES 2.0 (protocolo basado en el plugin de Dr.Hell,
*  Copyright (C)Dr.Hell, 2002-2004). El dibujo esta en gpu_gl.h.
***********************************************************************/
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#include "time.h"
#include "port.h"
#include "perf.h"
#include "gl_min.h"

#define VIDEO_WIDTH 320
#define VIDEO_PITCH 640

typedef unsigned int Uint32;
typedef signed int Sint32;
typedef unsigned short Uint16;
typedef signed short Sint16;
typedef unsigned char Uint8;
typedef signed char Sint8;

typedef struct {
	Uint32 Version;
	Uint32 GPU_gp1;
	Uint32 Control[256];
	Uint8 FrameBuffer[0x100000];
} GPUFreeze_t;

#define	FRAME_BUFFER_SIZE (1024*512*2)
#define	FRAME_WIDTH	1024
#define	FRAME_HEIGHT 512

#define video_RGB_color16(R,G,B)	(((((R)&0xF8)<<8)|(((G)&0xFC)<<3)|(((B)&0xF8)>>3)))
#define	FRAME_OFFSET(x,y)	(((y)<<10)+(x))
#define	GPU_RGB16(rgb) ((((rgb)&0xF80000)>>9)|(((rgb)&0xF800)>>6)|(((rgb)&0xF8)>>3))

// Frameskip globals (desactivado para evitar tirones irregulares)
Uint32 firstTime = 1;
Uint32 autoFrameSkip = 0;
Sint32 framesToSkip = 0;
Sint32 frameRateCounter = 0;
Sint32 frameRate = 60;
Uint32 systicks = 0;
Sint32 Skip = 0;
Sint32 updateLace = 0;

Sint32 isPAL = 0;

Uint32 writeDmaWidth, writeDmaHeight;

Sint32 px,py;
Sint32 x_start,y_start,x_end,y_end;
Uint16 *pvram;

Sint32 GPU_gp0;
Sint32 GPU_gp1;
Sint32 FrameToRead;
Sint32 FrameToWrite;
Sint32 FrameWidth;
Sint32 FrameCount;
Sint32 FrameIndex;
union {
	Sint8 S1[64];
	Sint16 S2[32];
	Sint32 S4[16];
	Uint8 U1[64];
	Uint16 U2[32];
	Uint32 U4[16];
} PacketBuffer;
Sint32 PacketCount;
Sint32 PacketIndex;
Sint32 TextureWindow[4];
Sint32 DrawingArea[4];
Sint32 DrawingOffset[2];
Sint32 DisplayArea[8];
Uint32 Masking;
Uint32 PixelMSB;
Sint32 OtherEnv[16];
Sint32 DrawingCount[4];
Sint32 DisplayCount[4];
Uint16* FrameBuffer;

/*----------------------------------------------------------------------
Table
----------------------------------------------------------------------*/

static const Uint8 PacketSize[256] = {
	0, 0, 2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	3, 3, 3, 3, 6, 6, 6, 6, 4, 4, 4, 4, 8, 8, 8, 8,
	5, 5, 5, 5, 8, 8, 8, 8, 7, 7, 7, 7, 11, 11, 11, 11,
	2, 2, 2, 2, 0, 0, 0, 0, 3, 3, 3, 3, 3, 3, 3, 3,
	3, 3, 3, 3, 0, 0, 0, 0, 4, 4, 4, 4, 4, 4, 4, 4,
	2, 2, 2, 2, 3, 3, 3, 3, 1, 1, 1, 1, 2, 2, 2, 2,
	1, 1, 1, 1, 2, 2, 2, 2, 1, 1, 1, 1, 2, 2, 2, 2,
	3, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	2, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

static const Uint16 HorizontalResolution[8] = {
	256, 368, 320, 384, 512, 512, 640, 640
};

static const Uint16 VerticalResolution[4] = {
	240, 480, 256, 480
};

/* ---------- Estado ---------- */

#define	GetMem(p1)	malloc((p1))
#define CopyMemory(Destination,Source,Length) memcpy((Destination),(Source),(Length))
#define	CopyMem(p1,p2,p3)	CopyMemory((p1),(p2),(p3))

template<typename T>
INLINE T Min2 (const T _a, const T _b) { return (_a<_b)?_a:_b; }

static const Uint8 TextureMask[32] = {
	255, 7, 15, 7, 31, 7, 15, 7, 63, 7, 15, 7, 31, 7, 15, 7,
	127, 7, 15, 7, 31, 7, 15, 7, 63, 7, 15, 7, 31, 7, 15, 7
};

#include "gpu_blit.h"
#include "gpu_gl.h"

/* transferencia CPU->VRAM que falta pasar a la GPU */
static int sub_pend = 0;

static void terminar_subida(void)
{
	if (!sub_pend) return;
	sub_pend = 0;
	int al = y_end - y_start;
	if (FrameToWrite > 0) al = py - y_start;      /* se corto a medias */
	subir_envuelto(x_start, y_start, x_end - x_start, al);
}

extern "C" const char *gpu_info(void)
{
	static const char *const nombre[M_TOTAL] = { "tex", "pal", "copia", "cpu", "video", "otro" };
	static char t[400];
	int n = snprintf(t, sizeof(t), " lotes=%u lect=%u ms_lect=%u copias=%u subidas=%u",
	                 cont_lotes, cont_lecturas, us_lecturas / 1000u, cont_copias, cont_subidas);
	for (int i = 0; i < M_TOTAL && n < (int)sizeof(t); i++) {
		if (!cont_motivo[i]) continue;
		n += snprintf(t + n, sizeof(t) - n, " %s=%u(%d,%d %dx%d)", nombre[i], cont_motivo[i],
		              ult_rect[i][0], ult_rect[i][1], ult_rect[i][2], ult_rect[i][3]);
	}
	cont_lotes = cont_lecturas = cont_subidas = us_lecturas = cont_copias = 0;
	memset(cont_motivo, 0, sizeof(cont_motivo));
	return t;
}

/* ---------- Lo que se ve ---------- */

static void gpuVideoOutput(void)
{
	int x0 = DisplayArea[0];
	int y0 = DisplayArea[1];
	int w0 = DisplayArea[2];
	int h0 = DisplayArea[3];
	int h1 = DisplayArea[7] - DisplayArea[5];

	if (h0 == 480) h1 = Min2(h1 * 2, 480);
	if (h0 == 256) h0 = 240;
	int filas = Min2(h1, h0);
	if (filas <= 0 || w0 <= 0) return;
	int arriba = 0;
	if (h1 > h0) y0 += (h1 - h0) / 2;
	else arriba = (h0 - h1) / 2;

	vaciar();
	if (GPU_gp1 & 0x00200000) {
		/* video de 24 bits (peliculas): se arma en la CPU */
		motivo = M_PELICULA;
		traer(x0, y0, x0 + w0 * 3 / 2, y0 + filas);
		motivo = M_GUARDAR;
		video_clear();
		const int salta = (h0 == 480) ? 2 : 1;
		Uint16 *d = SCREEN + (arriba / salta) * VIDEO_WIDTH;
		Uint16 *s = FrameBuffer + FRAME_OFFSET(x0, y0);
		for (int r = 0; r < filas / salta && y0 + r * salta < 512; r++) {
			switch (w0) {
			case 256: GPU_BlitWWDWW(s, d, 32); break;
			case 368: GPU_BlitWWWWWWWWS(s, d, 32, 4); break;
			case 320: GPU_BlitWW(s, d, 32); break;
			case 384: GPU_BlitWWWWWS(s, d, 32); break;
			case 512: GPU_BlitWWSWWSWS(s, d, 32); break;
			case 640: GPU_BlitWS(s, d, 32); break;
			}
			d += VIDEO_WIDTH;
			s += FRAME_WIDTH * salta;
		}
		port_imagen_gpu(NULL);
	} else {
		if (y0 + filas > 512) filas = 512 - y0;
		PortImagen img;
		img.tex = tex_vram;
		img.u0 = x0 / 1024.0f;
		img.u1 = Min2(x0 + w0, 1024) / 1024.0f;
		img.v0 = y0 / 512.0f;
		img.v1 = (y0 + filas) / 512.0f;
		img.arriba = (float)arriba / h0;
		img.alto = (float)filas / h0;
		port_imagen_gpu(&img);
	}
	video_flip();
}

/* ---------- Comandos ---------- */

static void gpuLoadImage(void)
{
	Uint16 x0 = PacketBuffer.U2[2] & 1023, y0 = PacketBuffer.U2[3] & 511;
	Uint16 w0 = PacketBuffer.U2[4], h0 = PacketBuffer.U2[5];
	FrameIndex = FRAME_OFFSET(x0, y0);
	if ((y0 + h0) > FRAME_HEIGHT) h0 = FRAME_HEIGHT - y0;
	FrameToWrite = w0 * h0;
	FrameCount = FrameWidth = w0;
	writeDmaWidth = w0;
	writeDmaHeight = h0;
	px = x_start = x0;
	py = y_start = y0;
	x_end = x_start + w0;
	y_end = y_start + h0;
	pvram = &FrameBuffer[py * 1024];
	sub_pend = FrameToWrite > 0;
	/* los pixeles del rectangulo que solo tiene la GPU y que comparten
	   mosaico se conservan: se sube exactamente el rectangulo escrito */
	updateLace = 1;
}

static void gpuStoreImage(void)
{
	Uint16 x0 = PacketBuffer.U2[2] & 1023, y0 = PacketBuffer.U2[3] & 511;
	Uint16 w0 = PacketBuffer.U2[4], h0 = PacketBuffer.U2[5];
	FrameIndex = FRAME_OFFSET(x0, y0);
	if ((y0 + h0) > FRAME_HEIGHT) h0 = FRAME_HEIGHT - y0;
	FrameToRead = w0 * h0;
	FrameCount = FrameWidth = w0;
	px = x_start = x0;
	py = y_start = y0;
	x_end = x_start + w0;
	y_end = y_start + h0;
	pvram = &FrameBuffer[py * 1024];
	motivo = M_LEER;
	traer(x0, y0, x0 + w0, y0 + h0);
	if (x0 + w0 > 1024) traer(0, y0, x0 + w0 - 1024, y0 + h0 + 1);
	motivo = M_GUARDAR;
	GPU_gp1 |= 0x08000000;
}

static void gpuMoveImage(void)
{
	int x0 = PacketBuffer.U2[2] & 1023, y0 = PacketBuffer.U2[3] & 511;
	int x1 = PacketBuffer.U2[4] & 1023, y1 = PacketBuffer.U2[5] & 511;
	int w0 = PacketBuffer.U2[6], h0 = PacketBuffer.U2[7];
	if ((y0 + h0) > FRAME_HEIGHT || (y1 + h0) > FRAME_HEIGHT || w0 > 1024) return;
	if (w0 <= 0 || h0 <= 0) return;
	updateLace = 1;
	if (x0 == x1 && y0 == y1) return;        /* copiar sobre si mismo: nada */
	/* lo dibujado por la GPU se copia en la GPU: leerlo obliga a esperarla,
	   y hay juegos que copian 2 pixeles en cada cuadro */
	if (x0 + w0 <= 1024 && x1 + w0 <= 1024 && hay_sucio(x0, y0, x0 + w0, y0 + h0)) {
		copiar_en_gpu(x0, y0, x1, y1, w0, h0);
		return;
	}
	motivo = M_COPIAR;
	traer(x0, y0, x0 + w0, y0 + h0);
	if (x0 + w0 > 1024) traer(0, y0, x0 + w0 - 1024, y0 + h0 + 1);
	motivo = M_GUARDAR;
	Uint16 *s = FrameBuffer + FRAME_OFFSET(x0, y0);
	Uint16 *d = FrameBuffer + FRAME_OFFSET(x1, y1);
	/* no salirse de la VRAM en la ultima linea */
	if ((y0 + h0) == FRAME_HEIGHT && x0 + w0 > 1024) h0--;
	if ((y1 + h0) == FRAME_HEIGHT && x1 + w0 > 1024) h0--;
	for (int f = 0; f < h0; f++, s += FRAME_WIDTH, d += FRAME_WIDTH)
		for (int i = 0; i < w0; i++) d[i] = s[i];
	subir_envuelto(x1, y1, w0, h0);
	updateLace = 1;
}

static void gpuClearImage(void)
{
	updateLace = 0; /* igual que gpu_drhell: no mostrar justo despues de borrar */
	Uint32 c = PacketBuffer.S4[0];
	int x0 = PacketBuffer.S2[2], y0 = PacketBuffer.S2[3];
	int x1 = x0 + PacketBuffer.S2[4], y1 = y0 + PacketBuffer.S2[5];
	if (x0 < 0) x0 = 0;
	if (y0 < 0) y0 = 0;
	if (x1 > FRAME_WIDTH) x1 = FRAME_WIDTH;
	if (y1 > FRAME_HEIGHT) y1 = FRAME_HEIGHT;
	rellenar(x0, y0, x1 - x0, y1 - y0, GPU_RGB16(c));
}

static void gpuSendPacket(void)
{
	Uint32 temp = PacketBuffer.U4[0];
	Uint32 cmd = temp >> 24;

	if (cmd >= 0x20 && cmd <= 0x3F) { poligono(); return; }

	switch (cmd) {
		case 0x02:
			gpuClearImage();
			return;
		case 0x40: case 0x41: case 0x42: case 0x43:
			linea_psx(0);
			return;
		case 0x48: case 0x49: case 0x4A: case 0x4B:
		case 0x4C: case 0x4D: case 0x4E: case 0x4F:
			linea_psx(0);
			if ((PacketBuffer.U4[3] & 0xF000F000) != 0x50005000) {
				PacketBuffer.U4[1] = PacketBuffer.U4[2];
				PacketBuffer.U4[2] = PacketBuffer.U4[3];
				PacketCount = 1;
				PacketIndex = 3;
			}
			return;
		case 0x50: case 0x51: case 0x52: case 0x53:
			linea_psx(1);
			return;
		case 0x58: case 0x59: case 0x5A: case 0x5B:
		case 0x5C: case 0x5D: case 0x5E: case 0x5F:
			linea_psx(1);
			if ((PacketBuffer.U4[4] & 0xF000F000) != 0x50005000) {
				PacketBuffer.U1[3 + (2 * 4)] = PacketBuffer.U1[3 + (0 * 4)];
				PacketBuffer.U4[0] = PacketBuffer.U4[2];
				PacketBuffer.U4[1] = PacketBuffer.U4[3];
				PacketBuffer.U4[2] = PacketBuffer.U4[4];
				PacketCount = 2;
				PacketIndex = 3;
			}
			return;
		case 0x60: case 0x61: case 0x62: case 0x63:
			cuadro(PacketBuffer.S2[4], PacketBuffer.S2[5]);
			return;
		case 0x64: case 0x65: case 0x66: case 0x67:
			cuadro(PacketBuffer.S2[6], PacketBuffer.S2[7]);
			return;
		case 0x68: case 0x69: case 0x6A: case 0x6B:
		case 0x6C: case 0x6D: case 0x6E: case 0x6F:
			cuadro(1, 1);
			return;
		case 0x70: case 0x71: case 0x72: case 0x73:
		case 0x74: case 0x75: case 0x76: case 0x77:
			cuadro(8, 8);
			return;
		case 0x78: case 0x79: case 0x7A: case 0x7B:
		case 0x7C: case 0x7D: case 0x7E: case 0x7F:
			cuadro(16, 16);
			return;
		case 0x80:
			gpuMoveImage();
			return;
		case 0xA0:
			gpuLoadImage();
			return;
		case 0xC0:
			gpuStoreImage();
			return;
		case 0xE1:
			GPU_gp1 = (GPU_gp1 & ~0x000007FF) | (temp & 0x000007FF);
			return;
		case 0xE2:
			TextureWindow[0] = ((temp >> 10) & 0x1F) << 3;
			TextureWindow[1] = ((temp >> 15) & 0x1F) << 3;
			TextureWindow[2] = TextureMask[(temp >> 0) & 0x1F];
			TextureWindow[3] = TextureMask[(temp >> 5) & 0x1F];
			TextureWindow[0] &= ~TextureWindow[2];
			TextureWindow[1] &= ~TextureWindow[3];
			return;
		case 0xE3:
			DrawingArea[0] = temp & 0x3FF;
			DrawingArea[1] = (temp >> 10) & 0x3FF;
			return;
		case 0xE4:
			DrawingArea[2] = (temp & 0x3FF) + 1;
			DrawingArea[3] = ((temp >> 10) & 0x3FF) + 1;
			return;
		case 0xE5:
			DrawingOffset[0] = ((Sint32)temp<<(32-11))>>(32-11);
			DrawingOffset[1] = ((Sint32)temp<<(32-22))>>(32-11);
			return;
		case 0xE6:
			temp &= 3;
			GPU_gp1 = (GPU_gp1 & ~0x00001800) | (temp << 11);
			Masking = (temp << 2) & 0x8;
			PixelMSB = temp << 15;
			return;
	}
}

/* una palabra de comando */
static inline void palabra_gp0(Uint32 data)
{
	if (PacketCount) {
		PacketCount--;
		PacketBuffer.U4[PacketIndex++] = data;
	} else {
		PacketBuffer.U4[0] = data;
		PacketCount = PacketSize[data >> 24];
		PacketIndex = 1;
	}
	if (!PacketCount)
		gpuSendPacket();
}

/*----------------------------------------------------------------------
Other
----------------------------------------------------------------------*/

INLINE void gpuReset(void)
{
	GPU_gp1 = 0x14802000;
	TextureWindow[2] = 255;
	TextureWindow[3] = 255;
	DrawingArea[2] = 256;
	DrawingArea[3] = 240;
	DisplayArea[2] = 256;
	DisplayArea[3] = 240;
	DisplayArea[6] = 256;
	DisplayArea[7] = 240;
}

/*----------------------------------------------------------------------
Plugin Functions
----------------------------------------------------------------------*/

Sint32 GPU_init(void)
{
	FrameBuffer = (Uint16*)calloc(FRAME_BUFFER_SIZE, 1);
	Skip = 0;
	sub_pend = 0;
	gl_crear();
	gpuReset();
	return 0;
}

Sint32 GPU_shutdown(void)
{
	gl_destruir();
	free(FrameBuffer);
	FrameBuffer = NULL;
	return 0;
}

void GPU_writeData(Uint32 data)
{
	PERF(P_GPU);
	GPU_gp1 &= ~0x14000000;

	if (FrameToWrite > 0) {
		pvram[px] = (Uint16)data;
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
			if (++py >= y_end) {
				FrameToWrite = 0;
				terminar_subida();
				GPU_gp1 |= 0x14000000;
				return;
			}
		}
		pvram[px] = (Uint16)(data >> 16);
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
			if (++py >= y_end) { FrameToWrite = 0; terminar_subida(); }
		}
	} else {
		palabra_gp0(data);
	}
	GPU_gp1 |= 0x14000000;
}

void GPU_writeStatus(Uint32 data)
{
	switch (data >> 24) {
		case 0x00:
			terminar_subida();
			gpuReset();
			break;
		case 0x01:
		case 0x02:
			GPU_gp1 &= ~0x08000000;
			terminar_subida();
			PacketCount = FrameToRead = FrameToWrite = 0;
			break;
		case 0x03:
			GPU_gp1 = (GPU_gp1 & ~0x00800000) | ((data & 1) << 23);
			break;
		case 0x04:
			if (data == 0x04000000)
				PacketCount = 0;
			GPU_gp1 = (GPU_gp1 & ~0x60000000) | ((data & 3) << 29);
			break;
		case 0x05:
			DisplayArea[0] = data & 0x000003FF;
			DisplayArea[1] = (data & 0x000FFC00) >> 10;
			break;
		case 0x06:
			DisplayArea[4] = data & 0x00000FFF;
			DisplayArea[6] = (data & 0x00FFF000) >> 12;
			break;
		case 0x07:
			DisplayArea[5] = data & 0x000003FF;
			DisplayArea[7] = (data & 0x000FFC00) >> 10;
			break;
		case 0x08:
			OtherEnv[0x08] = (data >> 7) & 1;
			GPU_gp1 =
				(GPU_gp1 & ~0x007F0000) | ((data & 0x3F) << 17) |
				((data & 0x40) << 10);
			DisplayArea[2] = HorizontalResolution[(GPU_gp1 >> 16) & 7];
			DisplayArea[3] = VerticalResolution[(GPU_gp1 >> 19) & 3];
			isPAL = (data & 0x08) ? 1 : 0;
			break;
		case 0x09:
			OtherEnv[0x09] = data & 1;
			break;
		case 0x10:
			switch (data & 0xffff) {
				case 0:
				case 1:
				case 3:
					GPU_gp0 = (DrawingArea[1] << 10) | DrawingArea[0];
					break;
				case 4:
					GPU_gp0 = ((DrawingArea[3] - 1) << 10) | (DrawingArea[2] - 1);
					break;
				case 6:
				case 5:
					GPU_gp0 = (DrawingOffset[1] << 11) | DrawingOffset[0];
					break;
				case 7:
					GPU_gp0 = 2;
					break;
				default:
					GPU_gp0 = 0;
			}
			break;
	}
}

Uint32 GPU_readData(void)
{
	GPU_gp1 &= ~0x14000000;
	if (FrameToRead)
	{
		GPU_gp0 = pvram[px];
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
			if (++py >= y_end) {
				FrameToRead = 0;
				GPU_gp1 &= ~0x08000000;
				GPU_gp1 |= 0x14000000;
				return GPU_gp0;
			}
		}
		GPU_gp0 |= (Uint32)pvram[px] << 16;
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
			if (++py >= y_end) {
				FrameToRead = 0;
				GPU_gp1 &= ~0x08000000;
			}
		}
	}
	GPU_gp1 |= 0x14000000;
	return GPU_gp0;
}

Uint32 GPU_readStatus(void)
{
	return (GPU_gp1 | 0x1c000000) & ~0x00480000;
}

static Uint32 *lUsedAddr[3];
INLINE int CheckForEndlessLoop(Uint32 *laddr)
{
	if (laddr == lUsedAddr[1] || laddr == lUsedAddr[2]) return 1;

	if (laddr < lUsedAddr[0]) lUsedAddr[1] = laddr;
	else                      lUsedAddr[2] = laddr;
	lUsedAddr[0] = laddr;
	return 0;
}

Sint32 GPU_dmaChain(Uint32 * baseAddr, Uint32 dmaVAddr)
{
	PERF(P_GPU);
	Uint32 DMACommandCounter = 0;
	GPU_gp1 &= ~0x14000000;

	lUsedAddr[0] = lUsedAddr[1] = lUsedAddr[2] = (Uint32*)0xffffff;
	dmaVAddr &= 0x00FFFFFF;

	while (dmaVAddr != 0xFFFFFF) {
		Uint32 *address = baseAddr + (dmaVAddr >> 2);

		if (DMACommandCounter++ > 2000000) break;
		if (CheckForEndlessLoop(address)) break;

		Uint32 data = *address++;
		Uint32 count = data >> 24;
		Uint32 offset = data & 0x00FFFFFF;
		dmaVAddr = (dmaVAddr != offset) ? offset : 0xFFFFFF;

		while (count--) {
			data = *address++;
			palabra_gp0(data);
		}
	}

	GPU_gp1 |= 0x14000000;
	return 0;
}

#define MAXSKIP 6

static void FrameSkip(void)
{
	framesToSkip = 0;
	firstTime = 0;
}

void GPU_updateLace(void)
{
	PERF(P_GPU);
	GPU_gp1 ^= 0x80000000;

	framesToSkip = 0;
	Skip = 0;

#ifdef DEBUG_GPU_FPS
	frameRateCounter++;
	Uint32 newticks = gpuGetTime();
	Uint32 diffticks = newticks - systicks;
	if (diffticks >= 1000) {
		systicks = newticks;
		frameRate = (Sint32)(((double)frameRateCounter) * 1000.0 / (double)diffticks);
		frameRateCounter = 0;
		if (autoFrameSkip) {
			FrameSkip();
		}
	}
#endif

	vaciar();
	if (updateLace)
	{
		gpuVideoOutput();
		updateLace = 0;
	}
}

void GPU_writeDMA( unsigned short* src, unsigned short* dst, unsigned long src_advance, unsigned long w0, unsigned long h1, unsigned long dmaCount );
void GPU_writeDMA_Fast( unsigned char* src, unsigned char* dst, unsigned long src_advance, unsigned long w0, unsigned long h1, unsigned long dmaCount );

void GPU_writeDataMem(Uint32 * dmaAddress, Sint32 dmaCount)
{
	PERF(P_GPU);
	GPU_gp1 &= ~0x14000000;

	while (dmaCount > 0) {
		if (FrameToWrite > 0) {
			while (dmaCount > 0) {
				Uint32 data = *dmaAddress++;
				dmaCount--;

				if ((Uint32)px < FRAME_WIDTH && (Uint32)py < FRAME_HEIGHT)
					pvram[px] = (Uint16)data;
				if (++px >= x_end) {
					px = x_start;
					pvram += FRAME_WIDTH;
					if (++py >= y_end) {
						FrameToWrite = 0;
						terminar_subida();
						GPU_gp1 &= ~0x08000000;
						break;
					}
				}
				if ((Uint32)px < FRAME_WIDTH && (Uint32)py < FRAME_HEIGHT)
					pvram[px] = (Uint16)(data >> 16);
				if (++px >= x_end) {
					px = x_start;
					pvram += FRAME_WIDTH;
					if (++py >= y_end) {
						FrameToWrite = 0;
						terminar_subida();
						GPU_gp1 &= ~0x08000000;
						break;
					}
				}
			}
		} else {
			palabra_gp0(*dmaAddress++);
			dmaCount--;
		}
	}
	GPU_gp1 |= 0x14000000;
}

void GPU_readDataMem(Uint32 * dmaAddress, Sint32 dmaCount)
{
	PERF(P_GPU);
	if (FrameToRead == 0 || dmaCount <= 0) return;
	GPU_gp1 &= ~0x14000000;

	do {
		Uint32 data = (Uint32)pvram[px];
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
		}
		data |= (Uint32)pvram[px] << 16;
		*dmaAddress++ = data;
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
			if (++py >= y_end) {
				FrameToRead = 0;
				GPU_gp1 &= ~0x08000000;
				break;
			}
		}
	} while (--dmaCount > 0);

	GPU_gp1 |= 0x14000000;
}

long GPU_freeze(Uint32 p1, GPUFreeze_t * p2)
{
	if (p1 == 2) {
		Uint32 temp = *(Uint32 *)p2;
		return (temp <= 8) ? 1 : 0;
	}
	if (p2 == NULL || p2->Version != 1) return 0;

	if (p1 == 1) {
		terminar_subida();
		traer(0, 0, 1024, 512);
		p2->GPU_gp1 = GPU_gp1;
		CopyMem(p2->FrameBuffer, FrameBuffer, FRAME_BUFFER_SIZE);
		return 1;
	}
	if (p1 == 0) {
		GPU_gp1 = p2->GPU_gp1;
		CopyMem(FrameBuffer, p2->FrameBuffer, FRAME_BUFFER_SIZE);
		sub_pend = 0;
		vaciar();
		memset(sucio, 0, sizeof(sucio));
		subir(0, 0, 1024, 512);
		updateLace = 1;
		return 1;
	}
	return 0;
}
