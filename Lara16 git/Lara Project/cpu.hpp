#pragma once
#include "libs.hpp"
#include "ram.hpp"

constexpr uint32_t ADDRESS_MASK = 0x00FFFFFF;

constexpr uint64_t REG		= 0xFF00000000;	// 8 Bit Reg Index
constexpr uint64_t REGREG	= 0xFE00000000;	// 8 Bit Double Reg Index Data
constexpr uint64_t ADDR		= 0xFD00000000;	// 24 Bit Address
constexpr uint64_t IMM8		= 0xFC00000000;	// 8 Bit Data
constexpr uint64_t IMM16	= 0xFB00000000;	// 16 Bit Data
constexpr uint64_t IMM32	= 0xFA00000000;	// 32 Bit Data

enum DATASIZE {
	BYTE = 0xFF,		// 255
	WORD = 0xFFFF,      // 65535
	DWORD = 0xFFFFFFFF	// 4294967295
};

enum REGCODE
{
	D0, // Data 0
	D1, // Data 1
	D2, // Data 2
	D3, // Data 3
	A0, // Address 0
	A1, // Address 1
	A2, // Address 2
	A3, // Address 3
	IX, // Index X
	IY, // Index Y
	BPL, // Base  Point Low
	BPH, // Base  Point	High
	SPL, // Stack Point Low
	SPH, // Stack Point High
	PCL, // Program Counter Low
	PCH, // Program Counter High
};

enum FLAGS : U8 
{
	FLAG_Z = 0b10000000,
	FLAG_N = 0b01000000,
	FLAG_C = 0b00100000,
	FLAG_V = 0b00010000,
	FLAG_S = 0b00001000,
	FLAG_I = 0b00000100
};

enum OPCODECLASS : U8
{
	CPC,	// Control Process Class
	DPC,	// Data Process Class
	APC,	// Arithmetic Process Class
	JPC,	// Jump Process Class
	BPC,	// Bit Process Class
	SPC,	// Stack Process Class
	FPC,	// Flag Process Class
	PPC,	// Privileged Process Class
	BRAPC,	// Bcc Process Class
};

enum CPC : U8 {
	NOP, // No Operation
	TRAP,// TRAP SP -= 4, MEM[SP].L <- ((F << 24) | PC), S=1, PC <- [TT + (imm8 * 4)]
};

enum DPCMODS : U8
{
	MOVB, // MOVe Byte (Byte)Dest <- (Byte)Source
	MOVW, // MOVe Word (Word)Dest <- (Word)Source
	MOVL, // MOVe Long (Long)Dest <- (Long)Source
	LEA, // Load Effective Address Addr(24bit) (Addr(24bit))Dest <- (Addr(24bit))[Source]
};

enum APCMODS : U8
{
	ADDB, // ADD Byte Dest <- (Byte)Dest + (Byte)Source
	ADDW, // ADD Word Dest <- (Word)Dest + (Word)Source
	ADCB, // ADD Carry Byte Dest <- (Byte)Dest + (Byte)Source
	ADCW, // ADD Carry Word Dest <- (Word)Dest + (Word)Source
	SUBB, // SUB Byte Dest <- (Byte)Dest - (Byte)Source
	SUBW, // SUB Word Dest <- (Word)Dest - (Word)Source
	SBCB, // SUB Carry Byte Dest <- (Byte)Dest - (Byte)Source
	SBCW, // SUB Carry Word Dest <- (Word)Dest - (Word)Source
	MULW, // MUL Long Dest <- (Long)Dest * (Word)Source
	DIVW, // DIV Long Dest <- (Long)Dest / (Word)Source
	CMPB, // CMP Byte (Byte)Dest - (Byte)Source
	CMPW, // CMP Word (Word)Dest - (Word)Source
	CLRW, // CLR Word Dest <- (Word)0
	INCW, // INC Word Dest <- (Word)Dest + 1
	DECW, // DEC Word Dest <- (Word)Dest - 1
	NEGW, // NEG Word Dest <- 0 - (Word)Dest
};

enum JPCMODS : U8 {
	JMP, // JMP  PC <- Dest
	JCS, // JCS  (PC <- Dest) <= (C == 1)
	JCC, // JCC  (PC <- Dest) <= (C == 0)	
	JZS, // JZS  (PC <- Dest) <= (Z == 1)
	JZC, // JZC  (PC <- Dest) <= (Z == 0)
	JNS, // JNS  (PC <- Dest) <= (N == 1)
	JNC, // JNC  (PC <- Dest) <= (N == 0)
	JVS, // JVS  (PC <- Dest) <= (V == 1)
	JVC, // JVC  (PC <- Dest) <= (V == 0)
	JGE, // JGE  (PC <- Dest) <= (N == 1 Xor V == 1) == 0
	JGT, // JGT  (PC <- Dest) <= (N == 1 Xor V == 1) == 0 && Z == 0
	JLE, // JLE  (PC <- Dest) <= (N == 1 Xor V == 1 || Z == 1)
	JLT, // JLT  (PC <- Dest) <= (N == 1 Xor V == 1)
	CALL,// CALL SP -= 4, MEM[SP] <- PC, PC <- Dest
	RET, // RET  PC <- MEM[SP], SP += 4
};

enum BRAPC
{
	BRA,
	BCS,
	BCC,
	BZS,
	BZC,
	BNS,
	BNC,
	BVS,
	BVC,
	BGE,
	BGT,
	BLE,
	BLT,
	BSR,
};

enum BPCMODS : U8 {
	ANDB,
	ANDW,
	ORB,
	ORW,
	XORB,
	XORW,
	NOTB,
	NOTW,
	SHLB,
	SHLW,
	SHRB,
	SHRW,
	ROLB,
	ROLW,
	RORB,
	RORW,
};

enum SPCMODS : U8 {
	PUSHB,
	PUSHW,
	POPB,
	POPW,
	PUSHA,
	POPA,
	PUSHF,
	POPF,
};

enum FPCMODS : U8 {
	SEC, // SEC C <- 1
	CLC, // CLC C <- 0
	SEZ, // SEZ Z <- 1
	CLZ, // CLZ Z <- 0
	SEN, // SEN N <- 1
	CLN, // CLN N <- 0
	SEV, // SEV V <- 1
	CLV, // CLV V <- 0
	SEQ, // SEQ Reg <- (bool)(Z == 1)
	SNE, // SNE Reg <- (bool)(Z == 0)
	SGE, // SGE Reg <- (bool)(N == 1 Xor V == 1) == 0
	SGT, // SGT Reg <- (bool)(N == 1 Xor V == 1) == 0 && Z == 0
	SLE, // SLE Reg <- (bool)(N == 1 Xor V == 1 || Z == 1)
	SLT // SLT Reg <- (bool)(N == 1 Xor V == 1)
};

enum PPCMODS : U8 {
	INT,  // INT  SP -= 4, MEM[SP].L <- ((F << 24) | PC), S=1, PC <- [IT + (imm8 * 4)]
	IRET, // IRET PC <- MEM[SP].L & 0xFFFFFF, F <- (MEM[SP].L & 0xFF000000) >> 24, SP += 4
	SITB, // SITB IT <- A0:A1
	STTB, // STTB TT <- A0:A1
	GITB, // GITB A0:A1 <- IT
	GTTB, // GTTB A0:A1 <- TT
	SEI,  // SEI I = 1
	CLI,  // CLI I = 0
	HALT  // Wait for Hardware Interrupt Call
};

enum class Source : U8
{
	RegAll,		// D0,D1,D2,D3,A0,A1,A2,A3,IX,IY,BP,SP
	Imm8,		// Imm8	Data
	Imm16,		// Imm16 Data
	Imm32,		// Imm32 Data
	$Imm24,		// [Imm24] Address
	$regAregA	// [regA:regA] Address
};

enum class Dest : U8 {
	RegAll,		// D0,D1,D2,D3,A0,A1,A2,A3,IX,IY,BP,SP
	RegADregAD,	// RegA/D:RegA/D Combine
	$Imm24,		// [Imm24] Address
	$regAregA	// [regA:regA] Address
};

// Offset for only memory mods
enum class Offset : U8 {
	Nopoff,	// Nope Offset
	Imm16,		// Imm16 Data
	RegA,		// A Type Reg
	$Imm24W,	// [Imm24].W Address
	$regAregAW,	// [regA:regA].W Address
};

class CPU {
private:
	// Registers
	U16 registers[16] = {};
	U8  F  = 0x00;

	U64 Off(U8 offMod);
	U64 DestOff(U8 dest);
	U64 SourceOff(U8 dest);
	U32 CombineReg(U8 regA, U8 regB);

	void Move(U64 dest, U64 source, U32 dsize);
	U32 ReadOperand(U64 info, U32 dsize);
	void WriteOperand(U64 info, U32 data, U32 dsize);

	RAM* memory = nullptr;

public:
	U32 PC = 0x000000;
	U32 IT = 0x000000; // Default 64 Index
	U32 TT = 0x000100; // Default 64 Index
	bool Halt = false;

	bool DEBUG = false;
	bool SOUND_ENB = true;

	CPU(RAM* memoryptr, bool debug, bool sound_enabled);
	void Interrupt(U8 idx);
	U8 Fetch();
	U16 Fetch16();
	U32 Step();
};