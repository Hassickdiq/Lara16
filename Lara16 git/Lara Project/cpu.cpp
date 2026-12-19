#include "cpu.hpp"

using namespace std;

CPU::CPU(RAM* memoryptr, bool debug, bool sound_enabled) {
	memory = memoryptr; 
	DEBUG = debug;
	SOUND_ENB = sound_enabled;
	IT = 0x000000;
	TT = 0x000100;
	F |= FLAG_S;
	registers[SPH] = 0x01;
	registers[SPL] = 0x00;
}

void CPU::Interrupt(U8 idx) {
	if (!(F & FLAG_I)) return;

	U32 tbidxaddr = (IT + (idx * 4)) & ADDRESS_MASK;
	U8 b1 = memory->read8(tbidxaddr + 1);
	U8 b2 = memory->read8(tbidxaddr + 2);
	U8 b3 = memory->read8(tbidxaddr + 3);
	U32 addr = ((b1 << 16) | (b2 << 8) | b3) & ADDRESS_MASK;

	U32 sp = ((registers[SPH] << 16) | registers[SPL]) & ADDRESS_MASK;
	sp = (sp - 4) & ADDRESS_MASK;

	registers[SPH] = (sp >> 16) & 0xFFFF;
	registers[SPL] = sp & 0xFFFF;

	// Write Stack
	memory->write16(sp, ((F & 0xFF) << 8) | ((PC >> 16) & 0xFF));
	memory->write16(sp + 2, PC & 0xFFFF);

	if (DEBUG)
		cout << "INT" << (int)idx << ": SP: 0x" << hex << sp << " Go: 0x" << addr << dec << endl;
	PC = addr;
	Halt = false;
}

U32 CPU::CombineReg(U8 regA, U8 regB) {
	return (static_cast<U32>(registers[regA]) << 16) | static_cast<U32>(registers[regB]);
}

U64 CPU::Off(U8 offMod) {
	switch (offMod) 
	{
	case static_cast<U8>(Offset::Nopoff): {
		return 0;
	}
	case static_cast<U8>(Offset::Imm16): {
		U16 data = Fetch16();
		return data;
	}
	case static_cast<U8>(Offset::RegA): {
		U8 reg = Fetch();
		U16 data = registers[reg];
		return data;
	}
	case static_cast<U8>(Offset::$Imm24W): {
		U8 b1 = Fetch(); U8 b2 = Fetch(); U8 b3 = Fetch();
		U32 addr = (b1 << 16) | (b2 << 8) | b3;
		U16 data = memory->read16(addr);
		return data;
	}
	case static_cast<U8>(Offset::$regAregAW): {
		U8 regpack = Fetch();
		U32 addr = ((registers[(regpack & 0xF0) >> 4] << 16) | registers[regpack & 0xF]) & ADDRESS_MASK;
		U16 data = memory->read16(addr);
		return data;
	}
	default:
		return 0;
		break;
	}
}

U64 CPU::DestOff(U8 dest) {
	U8 dstMod = (dest & 0xC0) >> 6; // Dest Mod Bit
	U8 offMod = (dest & 0x38) >> 3; // Offset Mod Bit

	switch (dstMod)
	{
	case static_cast<U8>(Dest::RegAll): {	  // D0,D1,D2,D3,A0,A1,A2,A3,IX,IY,BP,SP Reg All
		U8 data = Fetch();
		return REG | data;
	}
	case static_cast<U8>(Dest::RegADregAD): { // regA/D:regA/D Combine
		U8 data = Fetch();
		return REGREG | data;
	}
	case static_cast<U8>(Dest::$Imm24): {	  // [Imm24] Address
		U8 b1 = Fetch(); U8 b2 = Fetch(); U8 b3 = Fetch();
		U32 addr = (b1 << 16) | (b2 << 8) | b3;
		addr += (I16)Off(offMod);
		return ADDR | (addr & ADDRESS_MASK);
	}
	case static_cast<U8>(Dest::$regAregA): {  // [regA:regA] Combine
		U8 data = Fetch();
		U32 addr = (registers[(data & 0xF0) >> 4] << 16) | registers[data & 0xF] & ADDRESS_MASK;
		addr += (I16)Off(offMod);
		return ADDR | (addr & ADDRESS_MASK);
	}
	default:
		return 0;
		break;
	}
}

U64 CPU::SourceOff(U8 source) {
	U8 srcMod = (source & 0xE0) >> 5; // Source Mod Bit
	U8 offMod = (source & 0x1C) >> 2; // Offset Mod Bit

	switch (srcMod)
	{
	case static_cast<U8>(Source::RegAll): { // Reg All D0,D1,D2,D3,A0,A1,A2,A3,IX,IY,BP,SP
		U8 data = Fetch() & 0xF;
		return REG | data;
	}
	case static_cast<U8>(Source::Imm8): { // Imm8 Data
		U8 data = Fetch();
		return IMM8 | data;
	}
	case static_cast<U8>(Source::Imm16): { // Imm16 Data
		U16 data = Fetch16();
		return IMM16 | data;
	}
	case static_cast<U8>(Source::Imm32): { // Imm32 Data
		U16 h = Fetch16(); U16 l = Fetch16();
		U32 data = (static_cast<U32>(h) << 16) | l;
		return IMM32 | data;
	}
	case static_cast<U8>(Source::$Imm24): { // [Imm24] Address
		U8 b1 = Fetch(); U8 b2 = Fetch(); U8 b3 = Fetch();
		U32 addr = (b1 << 16) | (b2 << 8) | b3;
		addr += (I16)Off(offMod);
		return ADDR | addr;
	}
	case static_cast<U8>(Source::$regAregA): {  // [regA:regA] Combine
		U8 data = Fetch();
		U32 addr = ((registers[(data & 0xF0) >> 4] << 16) | registers[data & 0xF]) & ADDRESS_MASK;
		addr += (I16)Off(offMod);
		return ADDR | addr;
	}
	default:
		return 0;
		break;
	}
}

U32 CPU::ReadOperand(U64 source, U32 dsize) {
	U8 tagSource = U8(source >> 32);

	U32 data = 0x0;

	switch (tagSource)
	{
	case 0xFF: {	// 8Bit Reg Index
		data = registers[static_cast<I32>(source)] & dsize;
		if (DEBUG)
			cout << "Reg" << static_cast<I32>(source) << ": 0x" << hex << data << dec << endl;
		break;
	}
	case 0xFD: { // [Imm24]
		U32 addr = source & ADDRESS_MASK;
		if (dsize == BYTE)
			data = memory->read8(addr);
		else if (dsize == WORD)
			data = memory->read16(addr);
		else if (dsize == DWORD)
			data = (static_cast<U32>(memory->read16(addr)) << 16) | memory->read16(addr + 2);
		if (DEBUG)
			cout << "[0x" << hex << addr << dec << "]: 0x" << hex << data << dec << endl;
		break;
	}
	case 0xFC: { // Imm8 Data
		data = U8(source) & dsize;
		if (DEBUG)
			cout << "Imm8" << ": 0x" << hex << data << dec << endl;
		break;
	}
	case 0xFB: { // Imm16 Data
		data = U16(source) & dsize;
		if (DEBUG)
			cout << "Imm16" << ": 0x" << hex << data << dec << endl;
		break;
	}
	case 0xFA: { // Imm32 Data
		data = U32(source) & dsize;
		if (DEBUG)
			cout << "Imm32" << ": 0x" << hex << data << dec << endl;
		break;
	}
	default:
		break;
	}
	return data;
}

void CPU::WriteOperand(U64 dest, U32 data, U32 dsize) {
	U8 tagDest = U8(dest >> 32);

	switch (tagDest)
	{
	case 0xFF: {
		I32 idx = static_cast<I32>(dest & 0xF);
		if (dsize == BYTE)
			registers[idx] = (registers[idx] & 0xFF00) | (data & 0x00FF);
		else
			registers[idx] = data & 0xFFFF;

		if (DEBUG)
			cout << "Reg" << idx << " <- 0x" << hex << data << dec << endl << "Reg" << idx << ": 0x" << hex << registers[idx] << dec << endl;
		break;
	}
	case 0xFE: {
		I32 regL = static_cast<I32>(dest & 0xF);
		I32 regH = static_cast<I32>((dest & 0xF0) >> 4);

		registers[regL] = data & 0xFFFF;
		registers[regH] = (data & 0xFFFF0000) >> 16;
		if (DEBUG)
			cout << "RegL" << regL << " <- 0x" << hex << registers[regL] << dec << endl << "RegH" << regH << " <- 0x" << hex << registers[regH] << dec << endl;
		break;
	}
	case 0xFD: {
		U32 addr = dest & ADDRESS_MASK;
		if (DEBUG)
			cout << "[0x" << hex << addr << dec << "] <- 0x" << hex << data << dec << endl;
		if (dsize == BYTE)
			memory->write8(addr, data);
		else if (dsize == WORD)
			memory->write16(addr, data);
		else if (dsize == DWORD) {
			memory->write16(addr, (data & 0xFFFF0000) >> 16);
			memory->write16(addr + 2, data & 0xFFFF);
		}
		break;
	}
	default:
		break;
	}
}

void CPU::Move(U64 dest, U64 source, U32 dsize) {
	U32 data = ReadOperand(source, dsize);
	WriteOperand(dest, data, dsize);
}

U8 CPU::Fetch() {
	return memory->read8(PC++);
}

U16 CPU::Fetch16() {
	U32 oPC = PC;
	PC += 2;
	return memory->read16(oPC);
}

U32 CPU::Step() {
	if (Halt) return PC;

	registers[PCH] = (PC & 0xFFFF0000) >> 16;
	registers[PCL] = (PC & 0xFFFF);
	U8 opcode = Fetch();
	U8 family = (opcode & 0xF0) >> 4;
	U8 mod = (opcode & 0x0F);

	DEBUG = memory->read8(0xFFFFFF);

	switch (family)
	{
	case DPC: { // Data Process Class
		U8 DO = Fetch();
		U8 SO = Fetch();

		U64 dest = DestOff(DO);
		U64 source = SourceOff(SO);

		switch (mod)
		{
		case MOVB: {
			if (DEBUG)
				cout << "Mov.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			Move(dest, source, BYTE);
			break;
		}
		case MOVW: {
			if (DEBUG)
				cout << "Mov.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			Move(dest, source, WORD);
			break;
		}
		case MOVL: {
			if (DEBUG)
				cout << "Mov.L Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			Move(dest, source, DWORD);
			break;
		}
		case LEA: {
			if (DEBUG)
				cout << "Lea Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;

			U32 data = ((U32)source) & ADDRESS_MASK;
			WriteOperand(dest, data, DWORD);
			break;
		}
		default:
			break;
		}
		break;
	}
	case APC: { // Arithmetic Process Class
		U8 DO = 0;
		U8 SO = 0;

		U64 dest = 0;
		U64 source = 0;

		U32 result = 0;
		U32 dsize = 0;
		U32 val1 = 0;
		U32 val2 = 0;
		bool isSub = false;

		switch (mod)
		{
		case ADDB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Add.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 + val2;
			WriteOperand(dest, result, dsize);
			goto SetFlag;
			break;
		}
		case ADDW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Add.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);
			
			result = val1 + val2;
			WriteOperand(dest, result, dsize);
			goto SetFlag;
			break;
		}
		case ADCB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Adc.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 + val2 + (bool)(F & FLAG_C);
			WriteOperand(dest, result, dsize);
			goto SetFlag;
			break;
		}
		case ADCW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Adc.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 + val2 + (bool)(F & FLAG_C);
			WriteOperand(dest, result, dsize);
			goto SetFlag;
			break;
		}
		case SUBB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Sub.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 - val2;
			WriteOperand(dest, result, dsize);
			isSub = true;
			goto SetFlag;
			break;
		}
		case SUBW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Sub.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 - val2;
			WriteOperand(dest, result, dsize);
			isSub = true;
			goto SetFlag;
			break;
		}
		case SBCB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Sbc.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 - val2 - (bool)(F & FLAG_C);
			WriteOperand(dest, result, dsize);
			isSub = true;
			goto SetFlag;
			break;
		}
		case SBCW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Sbc.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 - val2 - (bool)(F & FLAG_C);
			WriteOperand(dest, result, dsize);
			isSub = true;
			goto SetFlag;
			break;
		}
		case MULW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "MUL.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			U32 signBit = (dsize + 1) / 2;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 * val2;
			WriteOperand(dest, result, dsize);

			if ((result & dsize) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;  // Zero
			if (result & signBit) F |= FLAG_N; else F &= ~FLAG_N;       // Negative
			break;
		}
		case DIVW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "DIV.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			U32 signBit = (dsize + 1) / 2;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 / val2;
			WriteOperand(dest, result, dsize);

			if ((result & dsize) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;  // Zero
			if (result & signBit) F |= FLAG_N; else F &= ~FLAG_N;       // Negative
			break;
		}
		case CMPB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Cmp.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 - val2;
			isSub = true;
			goto SetFlag;
			break;
		}
		case CMPW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Cmp.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 - val2;
			isSub = true;
			goto SetFlag;
			break;
		}
		case CLRW: {
			DO = Fetch();
			dest = DestOff(DO);
			if (DEBUG)
				cout << "Clr.W Dest: 0x" << hex << dest << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);

			F |= FLAG_Z;      // Z = 1
			F &= ~FLAG_N;     // N = 0
			F &= ~FLAG_V;     // V = 0
			F &= ~FLAG_C;     // C = 0 
			WriteOperand(dest, 0, dsize);

			break;
		}
		case INCW: {
			DO = Fetch();
			dest = DestOff(DO);
			if (DEBUG)
				cout << "Inc.W Dest: 0x" << hex << dest << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);

			result = val1 + 1;
			WriteOperand(dest, result, dsize);

			U32 signBit = (dsize + 1) / 2;
			if ((result & dsize) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;  // Zero
			if (result & signBit) F |= FLAG_N; else F &= ~FLAG_N;       // Negative
			bool v = ((val1 ^ result) & (~val1) & signBit) != 0;			// Overflow
			if (v) F |= FLAG_V;
			else F &= ~FLAG_V;

			break;
		}
		case DECW: {
			DO = Fetch();
			dest = DestOff(DO);
			if (DEBUG)
				cout << "Dec.W Dest: 0x" << hex << dest << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);

			result = val1 - 1;
			WriteOperand(dest, result, dsize);

			U32 signBit = (dsize + 1) / 2;
			if ((result & dsize) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;  // Zero
			if (result & signBit) F |= FLAG_N; else F &= ~FLAG_N;       // Negative
			bool v = val1 & (~result) & signBit;						// Overflow
			if (v) F |= FLAG_V;
			else F &= ~FLAG_V;

			break;
		}
		case NEGW: {
			DO = Fetch();
			dest = DestOff(DO);
			if (DEBUG)
				cout << "Neg.W Dest: 0x" << hex << dest << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);

			result = 0 - val1;
			WriteOperand(dest, result, dsize);

			U32 signBit = (dsize + 1) / 2;
			if ((result & dsize) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;   // Zero
			if (result & signBit) F |= FLAG_N; else F &= ~FLAG_N;        // Negative
			if (val1 & result & signBit) F |= FLAG_V; else F &= ~FLAG_V; // Overflow

			break;
		}
		default:
			break;
		}
		break;

	SetFlag:
		U32 signBit = (dsize+1) / 2;

		// Zero
		if ((result & dsize) == 0) F |= FLAG_Z;
		else F &= ~FLAG_Z;

		// Negative
		if (result & signBit) F |= FLAG_N;
		else F &= ~FLAG_N;

		// Carry
		if (result > dsize) F |= FLAG_C;
		else F &= ~FLAG_C;

		// Overflow
		U32 v;
		if (isSub) {
			// SUB ve CMP icin: (val1 ve val2 farkli isaretli) VE (val1 ve result farkli isaretli)
			v = (val1 ^ val2) & (val1 ^ result) & signBit;
		}
		else {
			// ADD icin: (val1 ve val2 ayni isaretli) VE (val1 ve result farkli isaretli)
			v = (val1 ^ result) & (val2 ^ result) & signBit;
		}

		if (v) F |= FLAG_V;
		else F &= ~FLAG_V;

		if (DEBUG)	
			cout << "C: " << (bool)(F & FLAG_C) << endl << "Z: " << (bool)(F & FLAG_Z) << endl << "N: " << (bool)(F & FLAG_N) << endl << "V: " << (bool)(F & FLAG_V) << endl;

		break;
	}
	case JPC: { // Jump Process Class
		U8 SO = 0;
		U64 source = 0;

		switch (mod)
		{
		case JMP: {
			SO = Fetch();
			source = SourceOff(SO);
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			PC = addr;
			if (DEBUG)
				cout << "Jmp Source: 0x" << hex << PC << dec << endl;
			break;
		}
		case JCS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jcs Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if(F & FLAG_C) PC = addr;
			break;
		}
		case JCC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jcc Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (!(F & FLAG_C)) PC = addr;
			break;
		}
		case JZS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jzs Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (F & FLAG_Z) PC = addr;
			break;
		}
		case JZC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jzc Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (!(F & FLAG_Z)) PC = addr;
			break;
		}
		case JNS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jns Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (F & FLAG_N) PC = addr;
			break;
		}
		case JNC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jnc Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (!(F & FLAG_N)) PC = addr;
			break;
		}
		case JVS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jvs Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (F & FLAG_V) PC = addr;
			break;
		}
		case JVC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jvc Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (!(F & FLAG_V)) PC = addr;
			break;
		}
		case JGE: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jge Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (!((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V))) PC = addr;
			break;
		}
		case JGT: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jgt Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (!((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)) && !(F & FLAG_Z)) PC = addr;
			break;
		}
		case JLE: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jle Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)) || (F & FLAG_Z)) PC = addr;
			break;
		}
		case JLT: { 
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Jlt Source: 0x" << hex << source << dec << endl;
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V))) PC = addr;
			break;
		}
		case CALL: {
			SO = Fetch();
			source = SourceOff(SO);
			U32 addr = ReadOperand(source, DWORD) & ADDRESS_MASK;

			U32 sp = (registers[SPH] << 16) | registers[SPL];
			sp -= 4;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			memory->write16(sp, (PC >> 16) & 0xFFFF);  // PC'nin üst 8 biti
			memory->write16(sp + 2, PC & 0xFFFF);      // PC'nin alt 16 biti

			if (DEBUG)
				cout << "Call: SP: 0x" << hex << sp << dec << " Go: 0x" << hex << addr << endl;

			PC = addr;
			break;
		}
		case RET: {
			U32 sp = (registers[SPH] << 16) | registers[SPL];

			U16 addrH = memory->read16(sp);     // PC'nin üst 8 biti
			U16 addrL = memory->read16(sp + 2); // PC'nin alt 16 biti
			U32 addr = (addrH << 16) | addrL;

			sp += 4;
			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			if (DEBUG)
				cout << "Ret: SP: 0x" << hex << sp << dec << " Go: 0x" << hex << addr << endl;

			PC = addr;
			break;
		}
		default:
			break;
		}

		break;
	}
	case BRAPC: { // Branch Process Class
		U8 SO = 0;
		U64 source = 0;

		switch (mod)
		{
		case BRA: {
			SO = Fetch();
			source = SourceOff(SO);
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			PC = ((I32)PC + off) & ADDRESS_MASK;
			if (DEBUG)
				cout << "Bra Source: 0x" << hex << PC << dec << endl;
			break;
		}
		case BCS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bcs Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if(F & FLAG_C) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BCC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bcc Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (!(F & FLAG_C)) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BZS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bzs Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (F & FLAG_Z) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BZC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bzc Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (!(F & FLAG_Z)) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BNS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bns Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (F & FLAG_N) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BNC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bnc Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (!(F & FLAG_N)) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BVS: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bvs Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (F & FLAG_V) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BVC: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bvc Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (!(F & FLAG_V)) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BGE: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bge Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (!((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V))) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BGT: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Bgt Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (!((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)) && !(F & FLAG_Z)) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BLE: {
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Ble Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)) || (F & FLAG_Z)) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BLT: { 
			SO = Fetch();
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Blt Source: 0x" << hex << source << dec << endl;
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;
			if (((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V))) PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		case BSR: {
			SO = Fetch();
			source = SourceOff(SO);
			I32 off = ReadOperand(source, DWORD) & ADDRESS_MASK;
			if (off & 0x800000) off |= 0xFF000000;

			I32 sp = (registers[SPH] << 16) | registers[SPL];
			sp -= 4;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			memory->write16(sp, (PC >> 16) & 0xFFFF);  // PC'nin üst 8 biti
			memory->write16(sp + 2, PC & 0xFFFF);      // PC'nin alt 16 biti

			if (DEBUG)
				cout << "Bsr: SP: 0x" << hex << sp << dec << " Go: 0x" << hex << off << endl;

			PC = ((I32)PC + off) & ADDRESS_MASK;
			break;
		}
		default:
			break;
		}

		break;
	}
	case BPC: { // Bit Process Class
		U8 DO = 0;
		U8 SO = 0;

		U64 dest = 0;
		U64 source = 0;

		U32 result = 0;
		U32 dsize = 0;
		U32 val1 = 0;
		U32 val2 = 0;

		switch (mod)
		{
		case ANDB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "And.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 & val2;
			WriteOperand(dest, result, dsize);
			goto BSetFlag;
			break;
		}
		case ANDW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "And.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 & val2;
			WriteOperand(dest, result, dsize);
			goto BSetFlag;
			break;
		}
		case ORB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Or.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 | val2;
			WriteOperand(dest, result, dsize);
			goto BSetFlag;
			break;
		}
		case ORW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Or.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 | val2;
			WriteOperand(dest, result, dsize);
			goto BSetFlag;
			break;
		}
		case XORB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Xor.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 ^ val2;
			WriteOperand(dest, result, dsize);
			goto BSetFlag;
			break;
		}
		case XORW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Xor.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 ^ val2;
			WriteOperand(dest, result, dsize);
			goto BSetFlag;
			break;
		}
		case SHLB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Shl.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 << val2;
			WriteOperand(dest, result, dsize);

			break;
		}
		case SHLW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Shl.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 << val2;
			WriteOperand(dest, result, dsize);
			break;
		}
		case SHRB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Shr.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 >> val2;
			WriteOperand(dest, result, dsize);
			break;
		}
		case SHRW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Shr.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);
			val2 = ReadOperand(source, dsize);

			result = val1 >> val2;
			WriteOperand(dest, result, dsize);
			break;
		}
		case NOTB: {
			DO = Fetch();
			dest = DestOff(DO);
			if (DEBUG)
				cout << "Not.B Dest: 0x" << hex << dest << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize);

			result = ~val1;
			WriteOperand(dest, result, dsize);

			// Zero
			if ((result & dsize) == 0) F |= FLAG_Z;
			else F &= ~FLAG_Z;

			// Negative
			if (result & ((dsize + 1) / 2)) F |= FLAG_N;
			else F &= ~FLAG_N;
			F &= ~FLAG_C;
			F &= ~FLAG_V;
			break;
		}
		case NOTW: {
			DO = Fetch();
			dest = DestOff(DO);
			if (DEBUG)
				cout << "Not.W Dest: 0x" << hex << dest << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize);

			result = ~val1;
			WriteOperand(dest, result, dsize);
			// Zero
			if ((result & dsize) == 0) F |= FLAG_Z;
			else F &= ~FLAG_Z;

			// Negative
			if (result & ((dsize + 1) / 2)) F |= FLAG_N;
			else F &= ~FLAG_N;
			F &= ~FLAG_C;
			F &= ~FLAG_V;
			break;
		}
		case ROLB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Rol.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize) & 0xFF;
			val2 = ReadOperand(source, dsize);
			U8 cnt = val2 & 0x07;

			result = (cnt == 0) ? val1 : ((val1 << cnt) | (val1 >> (8 - cnt))) & 0xFF;
			WriteOperand(dest, result, dsize);

			if (val2 > 0) {
				if (result & 0x01) F |= FLAG_C; else F &= ~FLAG_C;
			}
			if ((result & 0xFF) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;
			if (result & 0x80) F |= FLAG_N; else F &= ~FLAG_N;
			F &= ~FLAG_V;
			break;
		}
		case ROLW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Rol.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize) & 0xFFFF;
			val2 = ReadOperand(source, dsize);
			U8 cnt = val2 & 0x0F;

			result = (cnt == 0) ? val1 : ((val1 << cnt) | (val1 >> (16 - cnt))) & 0xFFFF;
			WriteOperand(dest, result, dsize);

			if (val2 > 0) {
				if (result & 0x0001) F |= FLAG_C; else F &= ~FLAG_C;
			}
			if ((result & 0xFFFF) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;
			if (result & 0x8000) F |= FLAG_N; else F &= ~FLAG_N;
			F &= ~FLAG_V;
			break;
		}
		case RORB: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Ror.B Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = BYTE;
			val1 = ReadOperand(dest, dsize) & 0xFF;
			val2 = ReadOperand(source, dsize);
			U8 cnt = val2 & 0x07;

			result = (cnt == 0) ? val1 : ((val1 >> cnt) | (val1 << (8 - cnt))) & 0xFF;
			WriteOperand(dest, result, dsize);

			if (val2 > 0) {
				if (result & 0x80) F |= FLAG_C; else F &= ~FLAG_C;
			}
			if ((result & 0xFF) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;
			if (result & 0x80) F |= FLAG_N; else F &= ~FLAG_N;
			F &= ~FLAG_V;
			break;
		}
		case RORW: {
			DO = Fetch();
			SO = Fetch();
			dest = DestOff(DO);
			source = SourceOff(SO);
			if (DEBUG)
				cout << "Ror.W Dest: 0x" << hex << dest << dec << " <- Source: 0x" << hex << source << dec << endl;
			dsize = WORD;
			val1 = ReadOperand(dest, dsize) & 0xFFFF;
			val2 = ReadOperand(source, dsize);
			U8 cnt = val2 & 0x0F;

			result = (cnt == 0) ? val1 : ((val1 >> cnt) | (val1 << (16 - cnt))) & 0xFFFF;
			WriteOperand(dest, result, dsize);

			if (val2 > 0) {
				if (result & 0x8000) F |= FLAG_C; else F &= ~FLAG_C;
			}
			if ((result & 0xFFFF) == 0) F |= FLAG_Z; else F &= ~FLAG_Z;
			if (result & 0x8000) F |= FLAG_N; else F &= ~FLAG_N;
			F &= ~FLAG_V;
			break;
		}
		default:
			break;
		}

		if (DEBUG)
			cout << "C: " << (bool)(F & FLAG_C) << endl << "Z: " << (bool)(F & FLAG_Z) << endl << "N: " << (bool)(F & FLAG_N) << endl << "V: " << (bool)(F & FLAG_V) << endl;

		break;
	BSetFlag:
		U32 signBit = (dsize + 1) / 2;

		// Zero
		if ((result & dsize) == 0) F |= FLAG_Z;
		else F &= ~FLAG_Z;

		// Negative
		if (result & signBit) F |= FLAG_N;
		else F &= ~FLAG_N;

		// Carry
		if (result > dsize) F |= FLAG_C;
		else F &= ~FLAG_C;

		// Overflow
		U32 v = (val1 ^ result) & (val2 ^ result) & signBit;
		if (v) F |= FLAG_V;
		else F &= ~FLAG_V;

		if (DEBUG)
			cout << "C: " << (bool)(F & FLAG_C) << endl << "Z: " << (bool)(F & FLAG_Z) << endl << "N: " << (bool)(F & FLAG_N) << endl << "V: " << (bool)(F & FLAG_V) << endl;

		break;
	}
	case SPC: { // Stack Process Class
		U8 DO = 0;
		U8 SO = 0;
		U64 dest = 0;
		U64 source = 0;

		switch (mod)
		{
		case PUSHB: {
			SO = Fetch();
			source = SourceOff(SO);
			U8 data = ReadOperand(source, BYTE);

			U32 sp = ((registers[SPH] << 16) | registers[SPL]) & ADDRESS_MASK;
			sp = (sp - 1) & ADDRESS_MASK;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			// Write Stack
			memory->write8(sp, data);

			if (DEBUG)
				cout << "Push.B: SP: 0x" << hex << sp << endl;
			break;
		}
		case PUSHW: {
			SO = Fetch();
			source = SourceOff(SO);
			U16 data = ReadOperand(source, WORD);

			U32 sp = ((registers[SPH] << 16) | registers[SPL]) & ADDRESS_MASK;
			sp = (sp - 2) & ADDRESS_MASK;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			// Write Stack
			memory->write16(sp, data);

			if (DEBUG)
				cout << "Push.W: SP: 0x" << hex << sp << endl;
			break;
		}
		case POPB: {
			DO = Fetch();
			dest = DestOff(DO);

			U32 sp = (registers[SPH] << 16) | registers[SPL];
			U8 data = memory->read8(sp);

			// Read Stack
			WriteOperand(dest, data, BYTE);
			sp = (sp + 1) & ADDRESS_MASK;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			if (DEBUG)
				cout << "Pop.B: SP: 0x" << hex << sp << dec << " data: 0x" << hex << data << endl;
			break;
		}
		case POPW: {
			DO = Fetch();
			dest = DestOff(DO);

			U32 sp = (registers[SPH] << 16) | registers[SPL];
			U16 data = memory->read16(sp);

			// Read Stack
			WriteOperand(dest, data, WORD);
			sp = (sp + 2) & ADDRESS_MASK;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			if (DEBUG)
				cout << "Pop.W: SP: 0x" << hex << sp << dec << " data: 0x" << hex << data << endl;
			break;
		}
		case PUSHA: {
			U32 sp = ((registers[SPH] << 16) | registers[SPL]);

			// Write All Stack
			for (int i = 0; i <= 11; i++) {
				sp = (sp - 2) & ADDRESS_MASK;
				memory->write16(sp, registers[i]);
				if (DEBUG)
					cout << "Pusha: SP: 0x" << hex << sp << dec << " data: 0x" << hex << registers[i] << endl;
			}

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;
			break;
		}
		case POPA: {
			U32 sp = ((registers[SPH] << 16) | registers[SPL]);

			// Read All Stack
			for (int i = 11; i >= 0; i--) {
				registers[i] = memory->read16(sp);
				sp = (sp + 2) & ADDRESS_MASK;
				if (DEBUG)
					cout << "Popa: SP: 0x" << hex << sp << dec << " data: 0x" << hex << registers[i] << endl;
			}

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;
			break;
		}
		case PUSHF: {
			U32 sp = ((registers[SPH] << 16) | registers[SPL]);

			// Write Stack
			sp = (sp - 1) & ADDRESS_MASK;
			memory->write8(sp, F & 0xFF);
			if (DEBUG)
				cout << "Pushf: SP: 0x" << hex << sp << dec << " data: 0x" << hex << F << endl;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;
			break;
		}
		case POPF: {
			U32 sp = ((registers[SPH] << 16) | registers[SPL]);

			// Read Stack
			F = memory->read8(sp) & 0xFF;
			sp = (sp + 1) & ADDRESS_MASK;
			if (DEBUG)
				cout << "Popf: SP: 0x" << hex << sp << dec << " data: 0x" << hex << F << endl;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;
			break;
		}
		default:
			break;
		}

		break;
	}
	case CPC: { // Control Process Class
		switch (mod)
		{
		case NOP: {
			cout << "CRASH PC=0x" << hex << PC << " SP=0x" << registers[SPH] << ":" << registers[SPL] << " BP=0x" << registers[BPH] << ":" << registers[BPL] << dec << endl;
			for (int k = 0; k < 16; k += 2) {
				cout << "[SP+" << k << "]=0x" << hex << memory->read16((U32)(((U32)registers[SPH] << 16) | registers[SPL])) << dec << endl;
			}
			Halt = 1;
			break;
		}
		case TRAP: {
			U8 tbindex = Fetch();
			U32 tbidxaddr = (TT + (tbindex * 4)) & ADDRESS_MASK;

			U8 b1 = memory->read8(tbidxaddr + 1);
			U8 b2 = memory->read8(tbidxaddr + 2);
			U8 b3 = memory->read8(tbidxaddr + 3);
			U32 addr = ((b1 << 16) | (b2 << 8) | b3) & ADDRESS_MASK;

			U32 sp = ((registers[SPH] << 16) | registers[SPL]) & ADDRESS_MASK;
			sp = (sp - 4) & ADDRESS_MASK;

			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;
			
			// Write Stack
			memory->write16(sp, ((F & 0xFF) << 8) | ((PC >> 16) & 0xFF));
			memory->write16(sp + 2, PC & 0xFFFF);

			if (DEBUG)
				cout << "Trap: SP: 0x" << hex << sp << " Go: 0x" << addr << dec << endl;
			PC = addr;
			break;
		}
		default:
			break;
		}

		break;
	}
	case FPC: { // Flag Process Class
		switch (mod)
		{
		case SEC: {
			F |= FLAG_C;
			if (DEBUG)
				cout << "Sec C <- 1" << endl;
			break;
		}
		case CLC: {
			F &= ~FLAG_C;
			if (DEBUG)
				cout << "Clc C <- 0" << endl;
			break;
		}
		case SEZ: {
			F |= FLAG_Z;
			if (DEBUG)
				cout << "Sez Z <- 1" << endl;
			break;
		}
		case CLZ: {
			F &= ~FLAG_Z;
			if (DEBUG)
				cout << "Clz Z <- 0" << endl;
			break;
		}
		case SEN: {
			F |= FLAG_N;
			if (DEBUG)
				cout << "Sen N <- 1" << endl;
			break;
		}
		case CLN: {
			F &= ~FLAG_N;
			if (DEBUG)
				cout << "Cln N <- 0" << endl;
			break;
		}
		case SEV: {
			F |= FLAG_V;
			if (DEBUG)
				cout << "Sev V <- 1" << endl;
			break;
		}
		case CLV: {
			F &= ~FLAG_V;
			if (DEBUG)
				cout << "Clv V <- 0" << endl;
			break;
		}
		case SEQ: {
			U8 regidx = Fetch();
			registers[regidx] = static_cast<uint16_t>((bool)(F & FLAG_Z));
			break;
		}
		case SNE: {
			U8 regidx = Fetch();
			registers[regidx] = static_cast<uint16_t>((bool)(!(F & FLAG_Z)));
			break;
		}
		case SLT: {
			U8 regidx = Fetch();
			registers[regidx] = static_cast<uint16_t>((bool)((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)));
			break;
		}
		case SLE: {
			U8 regidx = Fetch();
			registers[regidx] = static_cast<uint16_t>((bool)(((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)) || (F & FLAG_Z)));
			break;
		}
		case SGT: {
			U8 regidx = Fetch();
			registers[regidx] = static_cast<uint16_t>((bool)(!((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V)) && !(F & FLAG_Z)));
			break;
		}
		case SGE: {
			U8 regidx = Fetch();
			registers[regidx] = static_cast<uint16_t>((bool)(!((bool)(F & FLAG_N) ^ (bool)(F & FLAG_V))));
			break;
		}
		default:
			break;
		}

		break;
	}
	case PPC: { // Privileged Process Class
		if (!(F & FLAG_S)){
			Interrupt(0xFF);
			break;
		}

		switch (mod)
		{
		case SITB: {
			IT = ((registers[A0] << 16) | registers[A1]) & ADDRESS_MASK;
			if (DEBUG)
				cout << "Sitb IT <- 0x" << hex << IT << dec << endl;
			break;
		}
		case STTB: {
			TT = ((registers[A0] << 16) | registers[A1]) & ADDRESS_MASK;
			if (DEBUG)
				cout << "Sttb TT <- 0x" << hex << TT << dec << endl;
			break;
		}
		case GITB: {
			registers[A0] = (IT & 0xFFFF0000) >> 16;
			registers[A1] = IT & 0xFFFF;
			if (DEBUG)
				cout << "Gitb A0:A1 <- 0x" << hex << IT << dec << endl;
			break;
		}
		case GTTB: {
			registers[A0] = (TT & 0x00FF0000) >> 16;
			registers[A1] = TT & 0xFFFF;
			if (DEBUG)
				cout << "Gttb A0:A1 <- 0x" << hex << TT << dec << endl;
			break;
		}
		case HALT: {
			if (DEBUG)
				cout << "Halt" << endl;
			Halt = true;
			break;
		}
		case SEI: {
			if (DEBUG)
				cout << "Sei I <- 1" << endl;
			F |= FLAG_I;
			break;
		}
		case CLI: {
			if (DEBUG)
				cout << "Cli I <- 0" << endl;
			F &= ~FLAG_I;
			break;
		}
		case INT: {
			U8 tbindex = Fetch();
			Interrupt(tbindex);
			break;
		}
		case IRET: {
			U32 sp = ((registers[SPH] << 16) | registers[SPL]) & ADDRESS_MASK;

			U16 hi = memory->read16(sp);        // Üst 8 bit: F (Flags), Alt 8 bit: PC'nin üst 8 biti (23..16)
			U16 lo = memory->read16(sp + 2);    // PC'nin alt 16 biti (15..0)

			F = (hi >> 8) & 0xFF;               // Bayrakları (Flags) geri yükle
			U32 addr = (((hi & 0xFF) << 16) | lo) & ADDRESS_MASK; // 24-bit PC'yi birleştir

			sp = (sp + 4) & ADDRESS_MASK;
			registers[SPH] = (sp >> 16) & 0xFFFF;
			registers[SPL] = sp & 0xFFFF;

			if (DEBUG)
				cout << "iret: SP: 0x" << hex << sp << " Go: 0x" << addr << " Flags: 0x" << (int)F << dec << endl;

			PC = addr;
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
	return PC;
}