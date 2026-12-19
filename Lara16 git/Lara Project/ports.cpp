#include "ports.hpp"
#include "tty.hpp"
#include <ctime>

using namespace std;

IOCHIP::IOCHIP(RAM* memory, CPU* _mycpu)
{
	machine = _mycpu;
	ram = memory;
}

void IOCHIP::targetd(int pindx)
{
	U32 portbase = pindx * 0xA;
	PORT44 port;
	port.type = memory[portbase + 0];
	port.go = memory[portbase + 1];

	for (int i = 0; i < 8; i++)
	{
		port.io[i] = memory[portbase + 2 + i];
	}

	switch (port.type)
	{
	case tTELETYPE:
	{
		cout << port.io[0];
		break;
	}
	case tDISK:
	{
		U8 MOD = port.go; // Process Mod

		U8 DISK = port.io[0] + 'A'; // Disk
		U16 LBA = (port.io[1] << 8) | port.io[2]; // Sector
		U32 DEST = (port.io[3] << 24) | (port.io[4] << 16) | (port.io[5] << 8) | port.io[6]; // Dest

		fstream disk;
		string diskf = "A.img";
		if (DISK >= 'A' && DISK <= 'P') {
			diskf[0] = DISK;

			disk.open(diskf, std::ios::in | std::ios::out | std::ios::binary | std::ios::ate);
		}
		else {
			cout << "*!" << endl;
			return;
		}

		switch (MOD)
		{
		case 1: { // Read
			if (!disk.is_open()) {
				if (DEBUG)
					std::cerr << "[DISKDRIVER] Disk " << diskf << " cannot be accessed" << endl;
				port.io[0] = 0x01;
				break;
			}

			std::streamoff offset = static_cast<std::streamoff>(LBA) * 512;

			disk.seekg(offset, ios::beg);
			if (!disk) {
				if (DEBUG)
					std::cerr << "[DISKDRIVER] Seek failed for LBA " << LBA << endl;
				port.io[0] = 0x01;
				break;
			}

			std::array<char, 512> buf{};
			disk.read(buf.data(), 512);
			std::streamsize readbytes = disk.gcount();

			if (DEBUG)
				std::cout << "[DISKDRIVER] " << readbytes << " bytes read from LBA " << LBA << "." << endl;

			for (std::streamsize i = 0; i < readbytes; ++i) {
				unsigned char b = static_cast<unsigned char>(buf[i]);
				ram->write8(DEST + i, (U16)b);
			}
			port.io[0] = 0x00;
			break;
		}
		case 2: { // Write
			if (!disk.is_open()) {
				if (DEBUG)
					std::cerr << "[DISKDRIVER] Disk " << diskf << " cannot be accessed for write" << endl;
				port.io[0] = 0x01;
				break;
			}

			std::streamoff offset = static_cast<std::streamoff>(LBA) * 512;

			disk.seekp(offset, ios::beg);
			if (!disk) {
				if (DEBUG)
					std::cerr << "[DISKDRIVER] Write seek failed for LBA " << LBA << endl;
				port.io[0] = 0x01;
				break;
			}

			std::array<char, 512> buf{};
			for (std::streamsize i = 0; i < 512; ++i) {
				buf[i] = static_cast<char>(ram->read8(DEST + i));
			}

			disk.write(buf.data(), 512);
			disk.flush();

			if (!disk) {
				if (DEBUG)
					std::cerr << "[DISKDRIVER] Write failed at LBA " << LBA << endl;
				port.io[0] = 0x01;
				break;
			}

			if (DEBUG)
				std::cout << "[DISKDRIVER] 512 bytes written to LBA " << LBA << "." << endl;

			port.io[0] = 0x00;
			break;
		}
		case 3: { // Disk Capacity
			if (!disk.is_open()) {
				port.io[0] = 0x01;
				break;
			}
			std::streampos capacity = disk.tellg();
			port.io[1] = static_cast<U8>(capacity) >> 8;
			port.io[2] = static_cast<U8>(capacity) & 0xFF;
			port.io[0] = 0x00;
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

	for (int i = 0; i < 8; i++)
	{
		memory[portbase + 2 + i] = port.io[i];
	}
}

// 8 bit
U8 IOCHIP::read8(uint32_t addr) {
	return memory[(addr & 0xFFF)];
}
void IOCHIP::write8(uint32_t addr, uint16_t value) {
	memory[(addr & 0xFFF)] = uint8_t(value);

	switch (addr)
	{
	case PORT0:{
		targetd(0);
		break;
	}
	case PORT1:{
		targetd(1);
		break;
	}
	case PORT2:{
		targetd(2);
		break;
	}
	case PORT3:{
		targetd(3);
		break;
	}
	case PORT4:{
		targetd(4);
		break;
	}
	case PORT5:{
		targetd(5);
		break;
	}
	case PORT6:{
		targetd(6);
		break;
	}
	case PORT7:{
		targetd(7);
		break;
	}
	default:
		break;
	}
}

// 16 bit
U16 IOCHIP::read16(uint32_t addr) {
	uint32_t a = addr & 0xFFF;
	return (U16(memory[a]) << 8) | U16(memory[a + 1]);
}
void IOCHIP::write16(uint32_t addr, uint16_t value) {
	memory[(addr & 0xFFF)] = uint8_t(value >> 8); memory[(addr & 0xFFF) + 1] = uint8_t(value);
}

int IOCHIP::execp(int pindx, PORT44* port)
{	
	U8 type = port->type;

	time_t now = time(nullptr);
	struct tm timeinfo;
	localtime_s(&timeinfo, &now); 

	memory[RTC + 0] = timeinfo.tm_sec;
	memory[RTC + 1] = timeinfo.tm_min;
	memory[RTC + 2] = timeinfo.tm_hour;
	memory[RTC + 3] = timeinfo.tm_mday;
	memory[RTC + 4] = timeinfo.tm_mon;
	memory[RTC + 5] = timeinfo.tm_year;
	memory[RTC + 6] = timeinfo.tm_wday;
	memory[RTC + 7] = 1;

	switch (type)
	{
	case tTELETYPE:{
		TTY* tty = (TTY*)devices[pindx];
		int c = 0;
		if (_kbhit()) {
			int c = _getch();
			port->io[0] = (U8)c;
			machine->Interrupt((U8)pindx);
		}
		break;
	}
	default:
		break;
	}
	
	return 0;
}

void IOCHIP::step()
{
	PORT44 port;

	for (int i = 0; i < 8; i++)
	{
		int base = i * 10;
		port.type = memory[base + 0];
		port.go = memory[base + 1];

		for (int i = 0; i < 8; i++)
		{
			port.io[i] = memory[base + 2 + i];
		}

		execp(i, &port);

		for (int i = 0; i < 8; i++)
		{
			memory[base + 2 + i] = port.io[i];
		}
	}
}