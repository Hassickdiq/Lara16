#include "libs.hpp"
#include "raylib.h"
#include "cpu.hpp"
#include "ram.hpp"
#include "ports.hpp"
#include "vdp.hpp"
#include "tty.hpp"
#include "timer.hpp"
#include "mouse.hpp"

using namespace std;

void LoadRom(RAM* memory) {
	U32 addr = 0x000000;

	ifstream file("rom.bin", std::ios::binary);

	int b;
	size_t offset = 0;

	while ((b = file.get()) != EOF) {
		memory->write8(addr++, b);
		++offset;
	}
	cout << "[SYSTEM] Loaded " << offset << " Byte" << endl;
}

int main(int argc, char* argv[]) {
	bool fsdb = false;
	bool cpudb = false;
	bool sound_enabled = false;
	int  scrmod = 0;
	U8	 bootdisk = 0x00;
	U32  memsize = 0xFFFF;
	string d = "A";
	int mod = 0;

	for (size_t i = 1; i < argc; i++)
	{
		string arg = argv[i];

		if (arg == "-ttysnd")
			sound_enabled = true;
		else if (arg == "-fsdb")
			fsdb = true;
		else if (arg == "-cpudb")
			cpudb = true;
		else if (arg == "-scrmod0") // No Screen
			scrmod = 0;
		else if (arg == "-scrmod1") // Tile Black/White Screen 1KB
			scrmod = 1;
		else if (arg == "-scrmod2") // 512x342 4Bit Color Screen 85.50KB
			scrmod = 2;
		else if (arg == "-mem") // 512x342 4Bit Color Screen 85.50KB
			mod = 1;
		else if (mod == 1)
		{
			memsize = stoi(arg);
			mod = 0;
		}
	}

	RAM* memory = new RAM(memsize, fsdb, sound_enabled);
	CPU* machine = new CPU(memory, cpudb, sound_enabled);
	// setup IOCHIP
	IOCHIP* iochip = new IOCHIP(memory, machine);
	memory->iochip = iochip;
	memory->machine = machine;
	// devices
	TIMER* timer = new TIMER();
	timer->irq = 0;
	TTY* tty = new TTY();
	tty->irq = 1;
	MOUSE* mouse = new MOUSE();
	mouse->irq = 2;
	VDP* gchip = new VDP(memory, 0x0);
	gchip->irq = 3;
	
	for (int i = 0; i < 8; i++)
	{
		iochip->write8(i * 0xa, 0xff);
	}

	// timer port0
	iochip->devices[0] = timer;
	iochip->write8(0xA, tTIMER);
	// tty port1
	iochip->devices[1] = tty;
	iochip->write8(0, tTELETYPE);
	// disk port2
	iochip->write8(0x32, tDISK);
	// mouse port3
	iochip->write8(0x28, tMOUSE);
	iochip->devices[3] = mouse;
	// vdp port4
	iochip->write8(0x1E, tVDP);
	iochip->devices[4] = gchip;
	iochip->write8(0x14, tSCR32);

	const int CYCLES_PER_FRAME = 133333;
	LoadRom(memory);
	memory->write8(0xFFFFFF, false);
	cout << "[SYSTEM] Lara Booting Disk " << d << endl;
	cout << "[SYSTEM] " << (memsize + 1) / 1024 << "KB Memory" << endl;

	if (scrmod == 1) // Tile Screen 32*32 1KB
	{	
		SetTraceLogLevel(LOG_NONE);
		InitWindow(580, 580, "Lara16");
		SetTargetFPS(60);
		Font scrf = LoadFont("teletype\\scrf.ttf");
		SetTextureFilter(scrf.texture, TEXTURE_FILTER_POINT);

		while (!WindowShouldClose())
		{	
			// IRQs
			if (_kbhit()) {
				int c = _getch();
				memory->write8(0xE00004, (U8)c);
				memory->write8(0xE00005, 1);
				machine->Interrupt(0);
			}

			// CPU steping
			for (int i = 0; i < CYCLES_PER_FRAME; i++) {
				machine->Step();
			}

			// 32x32 Tile Screen
			BeginDrawing();
			ClearBackground(BLACK);
			char screen_buf[33 * 33];
			int buf_idx = 0;
			for (int row = 0; row < 32; row++) {
				for (int col = 0; col < 32; col++) {
					char ch = (char)memory->read8(0xE00040 + (row * 32) + col);
					screen_buf[buf_idx++] = (ch >= 32 && ch <= 256) ? ch : ' ';
				}
				screen_buf[buf_idx++] = '\n';
			}
			screen_buf[buf_idx] = '\0';

			DrawTextEx(scrf, screen_buf, { 0, 0 }, 16, 2, WHITE);

			EndDrawing();
		}
		CloseWindow();

		cout << "[SYSTEM] Lara Stoped" << endl;
		return 0;
	}
	else if (scrmod == 2)  // 512x342 4Bit Color Screen 85.50KB
	{
		SetTraceLogLevel(LOG_NONE);
		InitWindow(512, 342, "Lara16");
		SetTargetFPS(60);

		while (!WindowShouldClose())
		{	
			if (IsKeyPressed(KEY_F11))
				ToggleFullscreen();

			U8 mods = 0;
			if (IsKeyDown(KEY_LEFT_SHIFT) || IsKeyDown(KEY_RIGHT_SHIFT))   mods |= 0x01;
			if (IsKeyDown(KEY_LEFT_CONTROL) || IsKeyDown(KEY_RIGHT_CONTROL)) mods |= 0x02;
			if (IsKeyDown(KEY_LEFT_ALT) || IsKeyDown(KEY_RIGHT_ALT))     mods |= 0x04;
			int key;
			while ((key = GetKeyPressed())) {
				if (key == KEY_LEFT_SHIFT || key == KEY_RIGHT_SHIFT ||
					key == KEY_LEFT_CONTROL || key == KEY_RIGHT_CONTROL ||
					key == KEY_LEFT_ALT || key == KEY_RIGHT_ALT) {
					continue;
				}

				switch (key)
				{
				case KEY_ENTER:
					key = (U8)'\r';
					break;
				case KEY_KP_ENTER:
					key = (U8)'\r';
					break;
				case KEY_BACKSPACE:
					key = (U8)'\b';
					break;
				case KEY_TAB:
					key = (U8)'\t';
					break;
				default:
					break;
				}

				//cout << key << "|" << (int)mods;
				memory->write8(0xE00004, (U8)key);
				memory->write8(0xE00005, mods);
				machine->Interrupt(0);
				key = 0;
			}
			int c = 0;
			if (_kbhit()) {
				int c = _getch();
				memory->write8(0xE00004, (U8)c);
				memory->write8(0xE00005, 1);
				machine->Interrupt(0);
			}

			for (int i = 0; i < CYCLES_PER_FRAME; i++) {
				machine->Step();
				if (gchip->vsync)
					break;
			}

			BeginDrawing();
				ClearBackground(BLACK);
				//if (((VDP*)memory->gchip)->vsync)
					(gchip)->step(0x19);
			EndDrawing();
			gchip->vsync = false;
		}
		CloseWindow();

		cout << "[SYSTEM] Lara Stoped" << endl;
		return 0;
	}
	else {
		while (1)
		{
			iochip->step();
			for (int i = 0; i < CYCLES_PER_FRAME; i++) {
				machine->Step();
			}
		}
	}

	cout << "[SYSTEM] Lara Stoped" << endl;
	return 0;
}