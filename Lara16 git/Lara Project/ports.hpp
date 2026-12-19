#pragma once
#include "ram.hpp"
#include "cpu.hpp"
#include "libs.hpp"

#define PORTBASE (U32)0xFFFBFF

#define tTIMER		(U8)0x0
#define tTELETYPE	(U8)0x1
#define tDISK		(U8)0x2
#define tKEYBOARD	(U8)0x3
#define tMOUSE		(U8)0x4
#define tSCR32		(U8)0x5
#define tSCR85K		(U8)0x6
#define tVDP		(U8)0x7

#define PORT0 (U32)0x1
#define PORT1 (U32)0xB
#define PORT2 (U32)0x15
#define PORT3 (U32)0x1F
#define PORT4 (U32)0x29
#define PORT5 (U32)0x33
#define PORT6 (U32)0x3D
#define PORT7 (U32)0x47
#define RTC	  (U32)0x50

struct PORT44
{
	U8 type = 0;
	U8 go = 0;
	U8 io[8];
};

class IOCHIP
{
private:
	std::array<uint8_t, 0x400> memory;
	U32 basema = PORTBASE;
	void targetd(int pindx);
public:
	bool DEBUG = false;
	void* devices[8] = { nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr, nullptr };
	CPU* machine;
	RAM* ram;
	IOCHIP(RAM* memory, CPU* _mycpu);

	// 8bit
	U8 read8(uint32_t addr);
	void    write8(uint32_t addr, uint16_t value);

	// 16 bit
	U16 read16(uint32_t addr);
	void write16(uint32_t addr, uint16_t value);

	int execp(int pidx, PORT44* port);
	void step();
};