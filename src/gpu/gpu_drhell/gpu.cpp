/***********************************************************************
*
*	Dr.Hell's WinGDI GPU Plugin
*	Version 0.8
*	Copyright (C)Dr.Hell, 2002-2004
*
*	Drawing
*
***********************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/time.h>
#include <unistd.h>
#include "time.h"
#include "port.h"
#include "perf.h"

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

/*----------------------------------------------------------------------
Device Depended
----------------------------------------------------------------------*/

#define	GetMem(p1)	malloc((p1))
#define	FreeMem(p1)	free((p1))
#define CopyMemory(Destination,Source,Length) memcpy((Destination),(Source),(Length))
#define ZeroMemory(Destination,Length) memset((Destination),0,(Length))
#define	CopyMem(p1,p2,p3)	CopyMemory((p1),(p2),(p3))
#define	ZeroMem(p1,p2)	ZeroMemory((p1),(p2))

INLINE Uint32 gpuGetTime(void)
{
	struct timeval tv;
	gettimeofday(&tv, NULL);
	return (Uint32)(tv.tv_sec * 1000u + tv.tv_usec / 1000u);
}

INLINE void gpuOpenVideo(long p1)
{
	(void)p1;
	FrameBuffer = (Uint16*)GetMem(FRAME_BUFFER_SIZE);
	systicks = gpuGetTime();
	framesToSkip = 0;
	Skip = 0;
}

INLINE void gpuCloseVideo(void)
{
	FreeMem(FrameBuffer);
}

template<typename T>
INLINE T Min2 (const T _a, const T _b) { return (_a<_b)?_a:_b; }

#include "gpu_blit.h"

INLINE void gpuVideoOutput(void)
{
	static Sint16 old_res_horz = -1, old_res_vert = -1, old_rgb24 = -1;
	Sint16 x0 = DisplayArea[0];
	Sint16 y0 = DisplayArea[1];
	Sint16 w0 = DisplayArea[2];
	Sint16 h0 = DisplayArea[3];
	Sint16 h1 = DisplayArea[7] - DisplayArea[5];

	if (h0 == 480)
		h1 = Min2((Sint16)(h1 * 2), (Sint16)480);

	Uint16* dest_screen16 = SCREEN;
	Uint16* src_screen16  = FrameBuffer + FRAME_OFFSET(x0, y0);
	Uint32 isRGB24 = (GPU_gp1 & 0x00200000) ? 32 : 0;

	if (w0 != old_res_horz || h1 != old_res_vert || (Sint16)isRGB24 != old_rgb24)
	{
		old_res_horz = w0;
		old_res_vert = h1;
		old_rgb24 = (Sint16)isRGB24;
		video_clear();
	}

	int sizeShift = 1;
	if (h0 == 256) h0 = 240;
	else if (h0 == 480) sizeShift = 2;

	if (h1 > h0)
	{
		src_screen16 += ((h1 - h0) >> sizeShift) * FRAME_WIDTH;
		h1 = h0;
	}
	else if (h1 < h0)
	{
		dest_screen16 += ((h0 - h1) >> sizeShift) * VIDEO_WIDTH;
	}

	const int incY = (h0 == 480) ? 2 : 1;
	const int src_stride = (h0 == 480) ? (FRAME_WIDTH * 2) : FRAME_WIDTH;
	const int rows = h1 / incY;

	for (int r = 0; r < rows; r++)
	{
		switch (w0)
		{
		case 256:
			GPU_BlitWWDWW(src_screen16, dest_screen16, isRGB24);
			break;
		case 368:
			GPU_BlitWWWWWWWWS(src_screen16, dest_screen16, isRGB24, 4);
			break;
		case 320:
			GPU_BlitWW(src_screen16, dest_screen16, isRGB24);
			break;
		case 384:
			GPU_BlitWWWWWS(src_screen16, dest_screen16, isRGB24);
			break;
		case 512:
			GPU_BlitWWSWWSWS(src_screen16, dest_screen16, isRGB24);
			break;
		case 640:
			GPU_BlitWS(src_screen16, dest_screen16, isRGB24);
			break;
		}

		dest_screen16 += VIDEO_WIDTH;
		src_screen16  += src_stride;
	}

	video_flip();
}

/*----------------------------------------------------------------------
Drawing
----------------------------------------------------------------------*/

#include "gpu_draw.h"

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
	gpuOpenVideo(0);
	gpuReset();
	return 0;
}

Sint32 GPU_shutdown(void)
{
	gpuCloseVideo();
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
				GPU_gp1 |= 0x14000000;
				return;
			}
		}
		pvram[px] = (Uint16)(data >> 16);
		if (++px >= x_end) {
			px = x_start;
			pvram += FRAME_WIDTH;
			if (++py >= y_end) FrameToWrite = 0;
		}
	} else {
		if (PacketCount) {
			PacketCount--;
			PacketBuffer.U4[PacketIndex++] = data;
		} else {
			PacketBuffer.U4[0] = data;
			PacketCount = PacketSize[data >> 24];
			PacketIndex = 1;
		}
		if (!PacketCount)
		{
			gpuSendPacket();
		}
	}
	GPU_gp1 |= 0x14000000;
}

void GPU_writeStatus(Uint32 data)
{
	switch (data >> 24) {
		case 0x00:
			gpuReset();
			break;
		case 0x01:
		case 0x02:
			GPU_gp1 &= ~0x08000000;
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
			if (PacketCount) {
				PacketCount--;
				PacketBuffer.U4[PacketIndex++] = data;
			} else {
				PacketBuffer.U4[0] = data;
				PacketCount = PacketSize[data >> 24];
				PacketIndex = 1;
			}
			if (!PacketCount)
			{
				gpuSendPacket();
			}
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
						GPU_gp1 &= ~0x08000000;
						break;
					}
				}
			}
		} else {
			Uint32 temp = *dmaAddress++;
			dmaCount--;
			if (PacketCount) {
				PacketBuffer.U4[PacketIndex++] = temp;
				PacketCount--;
			} else {
				PacketBuffer.U4[0] = temp;
				PacketCount = PacketSize[temp >> 24];
				PacketIndex = 1;
			}
			if (!PacketCount)
			{
				gpuSendPacket();
			}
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
		p2->GPU_gp1 = GPU_gp1;
		CopyMem(p2->FrameBuffer, FrameBuffer, FRAME_BUFFER_SIZE);
		return 1;
	}
	if (p1 == 0) {
		GPU_gp1 = p2->GPU_gp1;
		CopyMem(FrameBuffer, p2->FrameBuffer, FRAME_BUFFER_SIZE);
		return 1;
	}
	return 0;
}
