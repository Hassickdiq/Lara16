#pragma once
#include "libs.hpp"

enum VDPCLASS
{
	MPC,
	GPC
};

enum MPC
{
	MSET8,
	MSET16,
	MSET32,
	MCPY8,
	MCPY16,
	MCPY32,
	MCMP8,
	MCMP16,
	MCMP32,
};

enum GPC
{
	GBLT,   // blit
	GBBLT,  // set background color and blit
	GDRCT,  // draw rectangle
	GDLIN,  // draw line
	GSETP,  // set color palet
	GSSCR,  // set screen (base, w, h)
	GSCOL,  // set color
	GSKCOL, // set key color
	GSVSYC, // Vsync
	GDUMP,  // screen dump
	GBLT1,  // blit for 1 bit
};

class VDP {
private:
	U32 ARegs[4] = {0, 0, 0, 0};
	U16 DRegs[8] = {0, 0, 0, 0};
	U32 scrbase = 0xE00040;
	U16 scrw = 512;
	U16 scrh = 342;
	U8 color = 0;
	U8 keycolor = 0;

	U8 bit4c[16][4] = 
	{
		{ 0x00, 0x00, 0x00, 255 }, // Black
		{ 0x80, 0x80, 0x80, 255 }, // Dark Gray
		{ 0x80, 0x00, 0x00, 255 }, // Dark Red
		{ 0xFF, 0x00, 0x00, 255 }, // Light Red
		{ 0x00, 0x80, 0x00, 255 }, // Dark Green
		{ 0x00, 0xFF, 0x00, 255 }, // Light Green
		{ 0x80, 0x80, 0x00, 255 }, // Dark Yellow
		{ 0xFF, 0xFF, 0x00, 255 }, // Light Yellow
		{ 0x00, 0x00, 0x80, 255 }, // Dark Blue
		{ 0x00, 0x00, 0xFF, 255 }, // Light Blue
		{ 0x80, 0x00, 0x80, 255 }, // Dark Magenta
		{ 0xFF, 0x00, 0xFF, 255 }, // Light Magenta
		{ 0x00, 0x80, 0x80, 255 }, // Dark Cyan
		{ 0x00, 0xFF, 0xFF, 255 }, // Light Cyan
		{ 0xC0, 0xC0, 0xC0, 255 }, // Light Gray
		{ 0xFF, 0xFF, 0xFF, 255 }, // White
	};

	int putpixel(U32 base, U16 w, U16 h, U8 byte, U16 x, U16 y);
	U8 getbit(U32 base, U16 w, U16 h, U16 x, U16 y);
	U8 getpixel(U32 base, U16 w, U16 h, U16 x, U16 y);
public:
	bool vsync = false;
	U32 iobase = 0xE15640;
	void* memory = nullptr;
	int irq = 0;

	VDP(void* mem, U32 base);
	void readio();
	int step(U8 proc);
};