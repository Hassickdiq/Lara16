#include "vdp.hpp"
#include "ram.hpp"
#include "raylib.h" 

using namespace std;

enum class AREG
{
	A0,
	A1,
	A2,
	A3
};

enum class DREG : int
{
	D0,
	D1,
	D2,
	D3,
	CX0,
	CY0,
	CX1,
	CY1,
};

VDP::VDP(void* mem, U32 base)
{	
	this->memory = mem;
	this->iobase = base;
}

int VDP::putpixel(U32 base, U16 w, U16 h, U8 color, U16 x, U16 y) {
	RAM* memory = (RAM*)this->memory;
	U16 clipx0 = DRegs[(int)DREG::CX0];
	U16 clipy0 = DRegs[(int)DREG::CY0];
	U16 clipx1 = DRegs[(int)DREG::CX1];
	U16 clipy1 = DRegs[(int)DREG::CY1];

	if (x >= clipx0 && x < clipx1 &&
		y >= clipy0 && y < clipy1 &&
		x < w && y < h)
	{
		U32 pitch = (w + 1) >> 1;
		U32 addr = base + (y * pitch) + (x >> 1);
		U8  cur = memory->read8(addr);

		if ((x & 1) == 0) {
			cur = (cur & 0x0F) | ((color & 0x0F) << 4);
		}
		else {
			cur = (cur & 0xF0) | (color & 0x0F);
		}

		memory->write8(addr, cur);
		return 0;
	}
	return 1;
}

U8 VDP::getpixel(U32 base, U16 w, U16 h, U16 x, U16 y) {
	if (x >= w || y >= h) {
		return 0;
	}

	RAM* memory = (RAM*)this->memory;
	U32 pitch = (w + 1) >> 1;
	U32 addr = base + (y * pitch) + (x >> 1);
	U8  val = memory->read8(addr);

	if ((x & 1) == 0) {
		return (val >> 4) & 0x0F;
	}
	else {
		return val & 0x0F;
	}
}

U8 VDP::getbit(U32 base, U16 w, U16 h, U16 x, U16 y)
{
	if (x >= w || y >= h)
		return 0;

	RAM* memory = (RAM*)this->memory;
	U16 stride = (w + 7) >> 3;
	U32 byteIndex = base + (y * stride) + (x >> 3);
	int bitIndex = 7 - (x & 7);

	return (memory->read8(byteIndex) >> bitIndex) & 1;
}

void VDP::readio()
{
	RAM* memory = (RAM*)this->memory;
	U32 Areg = 0;
	U16 Dreg = 0;
	U32 base = iobase;

	for (size_t i = 0; i < 4; i++)
	{
		Areg = ((U32)memory->read16(base)) << 16;
		base += 2;
		Areg |= memory->read16(base);
		base += 2;
		ARegs[i] = Areg;
		//cout << "A" << i << ": 0x" << hex << Areg << dec << endl;
	}

	for (size_t i = 0; i < 8; i++)
	{
		Dreg = memory->read16(base);
		base += 2;
		DRegs[i] = Dreg;
		//cout << "D" << i << ": 0x" << hex << Dreg << dec << endl;
	}
}

int VDP::step(U8 proc8)
{
	RAM* memory = (RAM*)this->memory;
	U8 prclss = proc8 >> 4;
	U8 promod = proc8 & 0xF;

	this->readio();	

	switch (prclss)
	{
	case MPC:
	{
		switch (promod)
		{
		case MSET8: {
			U32 base = ARegs[(int)AREG::A0];
			U8 data = DRegs[(int)(int)DREG::D0] & 0xFF;
			U32 mc = ARegs[(int)AREG::A1];
			for (U32 i = 0; i < mc; i++)
			{
				memory->write8(base, data);
				base++;
			}
			break;
		}
		case MSET16: {
			U32 base = ARegs[(int)AREG::A0];
			U16 data = DRegs[(int)(int)DREG::D0];
			U32 mc = ARegs[(int)AREG::A1];
			for (U32 i = 0; i < mc; i++)
			{
				memory->write16(base, data);
				base += 2;
			}
			break;
		}
		case MSET32: {
			U32 base = ARegs[(int)AREG::A0];
			U16 datah = DRegs[(int)DREG::D0];
			U16 datal = DRegs[(int)DREG::D1];
			U32 mc = ARegs[(int)AREG::A1];
			for (U32 i = 0; i < mc; i++)
			{
				memory->write16(base, datah);
				base += 2;
				memory->write16(base, datal);
				base += 2;
			}
			break;
		}
		case MCPY8: {
			U32 src = ARegs[(int)AREG::A0];
			U32 dst = ARegs[(int)AREG::A2];
			U32 mc = ARegs[(int)AREG::A1];
			for (U32 i = 0; i < mc; i++)
			{
				memory->write8(dst, memory->read8(src));
				dst++;
				src++;
			}
			break;
		}
		case MCPY16: {
			U32 src = ARegs[(int)AREG::A0];
			U32 dst = ARegs[(int)AREG::A2];
			U32 mc = ARegs[(int)AREG::A1];
			for (U32 i = 0; i < mc; i++)
			{
				memory->write16(dst, memory->read16(src));
				dst += 2;
				src += 2;
			}
			break;
		}
		case MCPY32: {
			U32 src = ARegs[(int)AREG::A0];
			U32 dst = ARegs[(int)AREG::A2];
			U32 mc = ARegs[(int)AREG::A1];
			for (U32 i = 0; i < mc; i++)
			{
				memory->write16(dst, memory->read16(src));
				dst += 2;
				src += 2;
				memory->write16(dst, memory->read16(src));
				dst += 2;
				src += 2;
			}
			break;
		}
		case MCMP8: {
			U32 src = ARegs[(int)AREG::A0];
			U32 dst = ARegs[(int)AREG::A2];
			U32 mc = ARegs[(int)AREG::A1];
			U16 equ = 0;
			for (U32 i = 0; i < mc; i++)
			{
				if (memory->read8(dst) != memory->read8(src)) {
					equ = 1;
					break;
				}
				dst++;
				src++;
			}
			memory->write16(iobase + 16, equ);
			break;
		}
		case MCMP16: {
			U32 src = ARegs[(int)AREG::A0];
			U32 dst = ARegs[(int)AREG::A2];
			U32 mc = ARegs[(int)AREG::A1];
			U16 equ = 0;
			for (U32 i = 0; i < mc; i++)
			{
				if (memory->read16(dst) != memory->read16(src)) {
					equ = 1;
					break;
				}
				dst += 2;
				src += 2;
			}
			memory->write16(iobase + 16, equ);
			break;
		}
		case MCMP32: {
			U32 src = ARegs[(int)AREG::A0];
			U32 dst = ARegs[(int)AREG::A2];
			U32 mc = ARegs[(int)AREG::A1];
			U16 equ = 0;
			for (U32 i = 0; i < mc; i++)
			{
				if (memory->read16(dst) != memory->read16(src)) {
					equ = 1;
					break;
				}
				dst += 2;
				src += 2;
				if (memory->read16(dst) != memory->read16(src)) {
					equ = 1;
					break;
				}
				dst += 2;
				src += 2;
			}
			memory->write16(iobase + 16, equ);
			break;
		}
		default:
			break;
		}

		break;
	}
	case GPC:
	{
		switch (promod)
		{
		case GBLT:
		{
			U32 data = ARegs[(int)AREG::A0];
			U16 start_x = DRegs[(int)DREG::D0];
			U16 y = DRegs[(int)DREG::D1];
			U16 w = DRegs[(int)DREG::D2];
			U16 h = DRegs[(int)DREG::D3];

			for (U16 dy = 0; dy < h; dy++)
			{
				U16 x = start_x;
				for (U16 dx = 0; dx < w; dx++)
				{
					U8 pixel = getpixel(data, w, h, dx, dy);
					//cout << "|" << hex << (int)pixel << dec;
					putpixel(scrbase, scrw, scrh, pixel, x, y);
					x++;
				}
				y++;
			}
			break;
		}
		case GBLT1:
		{
			U32 data = ARegs[(int)AREG::A0];
			U16 start_x = DRegs[(int)DREG::D0];
			U16 start_y = DRegs[(int)DREG::D1];
			U16 w = DRegs[(int)DREG::D2];
			U16 h = DRegs[(int)DREG::D3];

			if (start_x >= scrw || start_y >= scrh || w == 0 || h == 0)
				break;

			RAM* memory = (RAM*)this->memory;
			U16 stride = (w + 7) >> 3;
			U16 max_dy = (start_y + h > scrh) ? (scrh - start_y) : h;
			U16 max_dx = (start_x + w > scrw) ? (scrw - start_x) : w;

			for (U16 dy = 0; dy < max_dy; dy++)
			{
				U32 row_addr = data + (dy * stride);
				U16 sy = start_y + dy;
				U8 bits = 0;

				for (U16 dx = 0; dx < max_dx; dx++)
				{
					if ((dx & 7) == 0)
						bits = memory->read8(row_addr + (dx >> 3));

					if (bits & (0x80 >> (dx & 7)))
						putpixel(scrbase, scrw, scrh, color, start_x + dx, sy);
					else if (keycolor != 0xFF)
						putpixel(scrbase, scrw, scrh, keycolor, start_x + dx, sy);
				}
			}
			break;
		}
		case GBBLT:
		{
			U32 data = ARegs[(int)AREG::A0];
			U16 start_x = DRegs[(int)DREG::D0];
			U16 y = DRegs[(int)DREG::D1];
			U16 w = DRegs[(int)DREG::D2];
			U16 h = DRegs[(int)DREG::D3];

			for (U16 dy = 0; dy < h; dy++)
			{
				U16 x = start_x;
				for (U16 dx = 0; dx < w; dx++)
				{	
					U8 pixel = getpixel(data, w, h, dx, dy);
					//cout << "|" << hex << (int)pixel << dec;
					if (pixel == keycolor)
						putpixel(scrbase, scrw, scrh, color, x, y);
					else
						putpixel(scrbase, scrw, scrh, pixel, x, y);
					x++;
				}
				y++;
			}
			break;
		}
		case GDRCT:
		{
			U16 start_x = DRegs[(int)DREG::D0];
			U16 y = DRegs[(int)DREG::D1];
			U16 w = DRegs[(int)DREG::D2];
			U16 h = DRegs[(int)DREG::D3];

			for (U16 dy = 0; dy < h; dy++)
			{
				U16 x = start_x;
				for (U16 dx = 0; dx < w; dx++)
				{
					putpixel(scrbase, scrw, scrh, color, x, y);
					x++;
				}
				y++;
			}
			break;
		}
		case GSCOL:
		{
			U8 color = DRegs[(int)DREG::D0] & 0xf;
			this->color = color;
			break;
		}
		case GSKCOL:
		{
			U8 color = DRegs[(int)DREG::D0] & 0xf;
			this->keycolor = color;
			break;
		}
		case GSSCR:
		{
			U32 base = ARegs[(int)AREG::A0];
			U16 w = DRegs[(int)DREG::D0];
			U16 h = DRegs[(int)DREG::D1];
			scrbase = base;
			scrw = w;
			scrh = h;
			break;
		}
		case GSETP:
		{
			U32 pltbase = ARegs[(int)AREG::A0];
			for (int i = 0; i < 16; i++)
			{
				for (size_t j = 0; j < 3; j++)
				{
					bit4c[i][j] = memory->read8(pltbase);
					pltbase++;
				}
				bit4c[i][3] = 255;
				pltbase++;
			}

			break;
		}
		case GSVSYC:
		{
			vsync = true;
			break;
		}
		case GDUMP:
		{
			int base = scrbase;
			int sizex = scrw;
			int sizey = scrh;

			for (int y = 0; y < sizey; y++)
			{
				for (int x = 0; x < sizex; x++)
				{
					uint32_t addr = base + (y * (sizex / 2)) + (x >> 1);
					uint8_t  byte = memory->read8(addr);

					if ((x & 1) == 0)
						DrawPixel(x, y, *(Color*)bit4c[(byte >> 4) & 0x0F]);
					else
						DrawPixel(x, y, *(Color*)bit4c[byte & 0x0F]);
				}
			}

			break;
		}
		default:
			break;
		}

		break;
	}
	default:
		break;
	}

	return 0;
}