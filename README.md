# LARA16 Instruction Set Architecture (ISA) Reference

LARA16 is a 16-bit big-endian processor with a flat 24-bit address space (`0x000000` – `0xFFFFFF`, masked with `0x00FFFFFF`).

> **Conformance note:** This document describes the reference implementation in `cpu.cpp`. If this document and the implementation ever disagree, the implementation is authoritative. Any behavior not explicitly defined here is **undefined**.

---

## 1. Registers

The CPU has 16 16-bit registers (`registers[0..15]`), an 8-bit Flags register (`F`), and three 24-bit internal control registers (`PC`, `IT`, `TT`).

| Index | Name | Description |
| :--- | :--- | :--- |
| `0` | `D0` | Data Register 0 |
| `1` | `D1` | Data Register 1 |
| `2` | `D2` | Data Register 2 |
| `3` | `D3` | Data Register 3 |
| `4` | `A0` | Address Register 0 |
| `5` | `A1` | Address Register 1 |
| `6` | `A2` | Address Register 2 |
| `7` | `A3` | Address Register 3 |
| `8` | `IX` | Index Register X |
| `9` | `IY` | Index Register Y |
| `10` | `BPL` | Base Pointer Low 16 bits |
| `11` | `BPH` | Base Pointer High 16 bits |
| `12` | `SPL` | Stack Pointer Low 16 bits (initial: `0x0000`) |
| `13` | `SPH` | Stack Pointer High 16 bits (initial: `0x0001` → `SP = 0x010000`) |
| `14` | `PCL` | Program Counter Low 16 bits (read-only mirror) |
| `15` | `PCH` | Program Counter High 16 bits (read-only mirror) |

### Internal Control Registers
- **`PC` (24-bit):** Program Counter (reset `0x000000`).
- **`IT` (24-bit):** Interrupt Table base (default `0x000000`, 4 bytes per entry).
- **`TT` (24-bit):** Trap Table base (default `0x000100`, 4 bytes per entry).
- **`F` (8-bit):** Flags register (`FLAG_S` is set on reset).

### PC Synchronization
At the start of every `Step()`, `PCH:PCL` are overwritten with `PC`. Writing to `PCL`/`PCH` as registers does **not** change `PC`. This mirror is one-way and read-only.

---

## 2. Flags Register (`F`)

| Bit Mask | Flag | Description |
| :--- | :--- | :--- |
| `0b10000000` | `Z` (`FLAG_Z`) | Zero Flag |
| `0b01000000` | `N` (`FLAG_N`) | Negative Flag |
| `0b00100000` | `C` (`FLAG_C`) | Carry / Borrow Flag |
| `0b00010000` | `V` (`FLAG_V`) | Overflow Flag |
| `0b00001000` | `S` (`FLAG_S`) | Supervisor Mode Flag |
| `0b00000100` | `I` (`FLAG_I`) | Interrupt Enable Flag |

---

## 3. Data Sizes

| Name | Mask | Size |
| :--- | :--- | :--- |
| `BYTE` | `0xFF` | 8-bit |
| `WORD` | `0xFFFF` | 16-bit |
| `DWORD` | `0xFFFFFFFF` | 32-bit (addresses use 24 bits) |

---

## 4. Instruction Encoding

Every instruction starts with a 1-byte **opcode**:
- **Bits 7..4:** Family (`OPCODECLASS`)
- **Bits 3..0:** Operation modifier (`mod`)

| Family ID | Class | Description |
| :--- | :--- | :--- |
| `0x0` | `CPC` | Control Process Class |
| `0x1` | `DPC` | Data Process Class |
| `0x2` | `APC` | Arithmetic Process Class |
| `0x3` | `JPC` | Jump Process Class |
| `0x4` | `BPC` | Bitwise Process Class |
| `0x5` | `SPC` | Stack Process Class |
| `0x6` | `FPC` | Flag Process Class |
| `0x7` | `PPC` | Privileged Process Class |
| `0x8` | `BRAPC` | Relative Branch Process Class |

---

## 5. Addressing Modes & Offset Extension

Operands are encoded with descriptor bytes right after the opcode: Destination descriptor (`DO`) first, then Source descriptor (`SO`).

### Destination Descriptor (`DO`)
- **Bits 7..6:** `dstMod` (2 bits)
- **Bits 5..3:** `offMod` (3 bits, memory modes only)

| `dstMod` | Mode | Payload | Description |
| :--- | :--- | :--- | :--- |
| `0` | `RegAll` | 1 byte (`reg`) | Single 16-bit register (`D0`–`PCH`) |
| `1` | `RegADregAD` | 1 byte (`regH << 4 \| regL`) | Combined 32-bit register pair |
| `2` | `$Imm24` | 3 bytes (24-bit addr) + offset | Direct memory `[Imm24 + offset]` |
| `3` | `$regAregA` | 1 byte (`regH << 4 \| regL`) + offset | Indirect memory `[regH:regL + offset]` |

### Source Descriptor (`SO`)
- **Bits 7..5:** `srcMod` (3 bits)
- **Bits 4..2:** `offMod` (3 bits, memory modes only)

| `srcMod` | Mode | Payload | Description |
| :--- | :--- | :--- | :--- |
| `0` | `RegAll` | 1 byte (`reg & 0xF`) | Single 16-bit register |
| `1` | `Imm8` | 1 byte | 8-bit immediate |
| `2` | `Imm16` | 2 bytes | 16-bit immediate |
| `3` | `Imm32` | 4 bytes (`high16`, `low16`) | 32-bit immediate |
| `4` | `$Imm24` | 3 bytes + offset | Direct memory `[Imm24 + offset]` |
| `5` | `$regAregA` | 1 byte + offset | Indirect memory `[regH:regL + offset]` |

> **Note:** `DO` reserves 2 bits for `dstMod` (4 modes), while `SO` reserves 3 bits for `srcMod` (6 modes). As a result, the `offMod` bit positions differ (`DO`: bits 5..3, `SO`: bits 4..2). This is intentional.

### Memory Offset Modes (`offMod`)
The offset is sign-extended to 16-bit signed (`I16`) and added to the 24-bit base address.

| `offMod` | Mode | Payload | Description |
| :--- | :--- | :--- | :--- |
| `0` | `Nopoff` | None | Offset = `0` |
| `1` | `Imm16` | 2 bytes | Signed 16-bit immediate offset |
| `2` | `RegA` | 1 byte (`reg`) | Offset from `registers[reg]` |
| `3` | `$Imm24W` | 3 bytes | 16-bit offset read from `[Imm24]` |
| `4` | `$regAregAW` | 1 byte (`regH << 4 \| regL`) | 16-bit offset read from `[regH:regL]` |

`offMod` values **5–7** are reserved and behave as `Nopoff` (offset = `0`). This is the defined behavior of the reference implementation.

---

## 6. Flag Rules (Summary)

Unless noted otherwise, arithmetic/logic instructions compute:
- **Z** = `(result & sizeMask) == 0`
- **N** = sign bit of `result` (bit 7 for byte, bit 15 for word)
- **C** = `result > sizeMask` (unsigned overflow)
- **V** = signed overflow from operand signs

Exceptions:
- `MULW`, `DIVW`: only `Z` and `N` are updated.
- `INCW`, `DECW`, `NEGW`: `Z`, `N`, `V` are updated; **`C` is left unchanged**.
- `SHLB`, `SHLW`, `SHRB`, `SHRW`: **no flags are updated**.
- `ROLB`, `ROLW`, `RORB`, `RORW`: `C` is updated only if `Source > 0`; `V` is cleared; `Z`, `N` updated.
- `NOTB`, `NOTW`: `C` and `V` are cleared; `Z`, `N` updated.
- `ANDB`, `ANDW`, `ORB`, `ORW`, `XORB`, `XORW`: `Z`, `N` updated. `C` evaluates to `0` (logical results never exceed the size mask) and `V` evaluates to `0` under the generic overflow formula; both are cleared in practice.
- `CLRW`: `Z=1, N=0, V=0, C=0`.
- `CMPB`, `CMPW`: same flags as `SUB`, result discarded.

---

## 7. Opcode Reference

### `0x0_` — Control Process Class (`CPC`)

| Opcode | Mnemonic | Operands | Operation |
| :--- | :--- | :--- | :--- |
| `0x00` | `NOP` | None | No operation |
| `0x01` | `TRAP` | `imm8` | `SP -= 4`; `MEM[SP] <- (F << 24) \| PC`; `S <- 1`; `PC <- [TT + (imm8 * 4)]` |

---

### `0x1_` — Data Process Class (`DPC`)

| Opcode | Mnemonic | Operands | Operation |
| :--- | :--- | :--- | :--- |
| `0x10` | `MOVB` | `DO`, `SO` | `(Byte)Dest <- (Byte)Source` |
| `0x11` | `MOVW` | `DO`, `SO` | `(Word)Dest <- (Word)Source` |
| `0x12` | `MOVL` | `DO`, `SO` | `(Long)Dest <- (Long)Source` |
| `0x13` | `LEA` | `DO`, `SO` | `(Long)Dest <- (Addr24)Source` |

**`LEA` behavior:** `LEA` is intended for memory-mode sources (`$Imm24`, `$regAregA`), where it stores the computed effective 24-bit address without dereferencing. If `SO` is a register or immediate mode, the implementation masks the tagged operand value to 24 bits and stores it; such usage is **not meaningful** and should be avoided.

---

### `0x2_` — Arithmetic Process Class (`APC`)

| Opcode | Mnemonic | Operands | Operation | Flags |
| :--- | :--- | :--- | :--- | :--- |
| `0x20` | `ADDB` | `DO`, `SO` | `Dest <- (Byte)Dest + (Byte)Source` | `Z`, `N`, `C`, `V` |
| `0x21` | `ADDW` | `DO`, `SO` | `Dest <- (Word)Dest + (Word)Source` | `Z`, `N`, `C`, `V` |
| `0x22` | `ADCB` | `DO`, `SO` | `Dest <- (Byte)Dest + (Byte)Source + C` | `Z`, `N`, `C`, `V` |
| `0x23` | `ADCW` | `DO`, `SO` | `Dest <- (Word)Dest + (Word)Source + C` | `Z`, `N`, `C`, `V` |
| `0x24` | `SUBB` | `DO`, `SO` | `Dest <- (Byte)Dest - (Byte)Source` | `Z`, `N`, `C`, `V` |
| `0x25` | `SUBW` | `DO`, `SO` | `Dest <- (Word)Dest - (Word)Source` | `Z`, `N`, `C`, `V` |
| `0x26` | `SBCB` | `DO`, `SO` | `Dest <- (Byte)Dest - (Byte)Source - C` | `Z`, `N`, `C`, `V` |
| `0x27` | `SBCW` | `DO`, `SO` | `Dest <- (Word)Dest - (Word)Source - C` | `Z`, `N`, `C`, `V` |
| `0x28` | `MULW` | `DO`, `SO` | `Dest <- (Word)Dest * (Word)Source` | `Z`, `N` |
| `0x29` | `DIVW` | `DO`, `SO` | `Dest <- (Word)Dest / (Word)Source` | `Z`, `N` |
| `0x2A` | `CMPB` | `DO`, `SO` | Computes `(Byte)Dest - (Byte)Source` | `Z`, `N`, `C`, `V` |
| `0x2B` | `CMPW` | `DO`, `SO` | Computes `(Word)Dest - (Word)Source` | `Z`, `N`, `C`, `V` |
| `0x2C` | `CLRW` | `DO` | `Dest <- (Word)0` | `Z=1, N=0, V=0, C=0` |
| `0x2D` | `INCW` | `DO` | `Dest <- (Word)Dest + 1` | `Z`, `N`, `V` |
| `0x2E` | `DECW` | `DO` | `Dest <- (Word)Dest - 1` | `Z`, `N`, `V` |
| `0x2F` | `NEGW` | `DO` | `Dest <- 0 - (Word)Dest` | `Z`, `N`, `V` |

**`DIVW` division by zero:** if `Source == 0`, the reference implementation triggers `Interrupt(0xFF)` (vector entry at `IT + 0xFF * 4`) instead of performing the division.

---

### `0x3_` — Jump Process Class (`JPC`)

All `JPC` instructions read a 24-bit absolute target via `SO` (except `RET`).

| Opcode | Mnemonic | Operands | Condition / Operation |
| :--- | :--- | :--- | :--- |
| `0x30` | `JMP` | `SO` | `PC <- Source` |
| `0x31` | `JCS` | `SO` | Jump if `C == 1` |
| `0x32` | `JCC` | `SO` | Jump if `C == 0` |
| `0x33` | `JZS` | `SO` | Jump if `Z == 1` |
| `0x34` | `JZC` | `SO` | Jump if `Z == 0` |
| `0x35` | `JNS` | `SO` | Jump if `N == 1` |
| `0x36` | `JNC` | `SO` | Jump if `N == 0` |
| `0x37` | `JVS` | `SO` | Jump if `V == 1` |
| `0x38` | `JVC` | `SO` | Jump if `V == 0` |
| `0x39` | `JGE` | `SO` | Signed `>=` (`(N ^ V) == 0`) |
| `0x3A` | `JGT` | `SO` | Signed `>` (`(N ^ V) == 0 && Z == 0`) |
| `0x3B` | `JLE` | `SO` | Signed `<=` (`(N ^ V) == 1 \|\| Z == 1`) |
| `0x3C` | `JLT` | `SO` | Signed `<` (`(N ^ V) == 1`) |
| `0x3D` | `CALL` | `SO` | `SP -= 4`; `MEM[SP] <- PC`; `PC <- Source` |
| `0x3E` | `RET` | None | `PC <- MEM[SP]`; `SP += 4` |

---

### `0x4_` — Bitwise Process Class (`BPC`)

| Opcode | Mnemonic | Operands | Operation | Flags |
| :--- | :--- | :--- | :--- | :--- |
| `0x40` | `ANDB` | `DO`, `SO` | `Dest <- (Byte)Dest & (Byte)Source` | `Z`, `N` (`C`, `V` cleared in practice) |
| `0x41` | `ANDW` | `DO`, `SO` | `Dest <- (Word)Dest & (Word)Source` | `Z`, `N` (`C`, `V` cleared in practice) |
| `0x42` | `ORB` | `DO`, `SO` | `Dest <- (Byte)Dest \| (Byte)Source` | `Z`, `N` (`C`, `V` cleared in practice) |
| `0x43` | `ORW` | `DO`, `SO` | `Dest <- (Word)Dest \| (Word)Source` | `Z`, `N` (`C`, `V` cleared in practice) |
| `0x44` | `XORB` | `DO`, `SO` | `Dest <- (Byte)Dest ^ (Byte)Source` | `Z`, `N` (`C`, `V` cleared in practice) |
| `0x45` | `XORW` | `DO`, `SO` | `Dest <- (Word)Dest ^ (Word)Source` | `Z`, `N` (`C`, `V` cleared in practice) |
| `0x46` | `NOTB` | `DO` | `Dest <- ~(Byte)Dest` | `Z`, `N`, `C=0`, `V=0` |
| `0x47` | `NOTW` | `DO` | `Dest <- ~(Word)Dest` | `Z`, `N`, `C=0`, `V=0` |
| `0x48` | `SHLB` | `DO`, `SO` | `Dest <- (Byte)Dest << Source` | None |
| `0x49` | `SHLW` | `DO`, `SO` | `Dest <- (Word)Dest << Source` | None |
| `0x4A` | `SHRB` | `DO`, `SO` | `Dest <- (Byte)Dest >> Source` | None |
| `0x4B` | `SHRW` | `DO`, `SO` | `Dest <- (Word)Dest >> Source` | None |
| `0x4C` | `ROLB` | `DO`, `SO` | Rotate `(Byte)Dest` left by `Source & 7` | `C` (if `Source > 0`), `Z`, `N`, `V=0` |
| `0x4D` | `ROLW` | `DO`, `SO` | Rotate `(Word)Dest` left by `Source & 15` | `C` (if `Source > 0`), `Z`, `N`, `V=0` |
| `0x4E` | `RORB` | `DO`, `SO` | Rotate `(Byte)Dest` right by `Source & 7` | `C` (if `Source > 0`), `Z`, `N`, `V=0` |
| `0x4F` | `RORW` | `DO`, `SO` | Rotate `(Word)Dest` right by `Source & 15` | `C` (if `Source > 0`), `Z`, `N`, `V=0` |

---

### `0x5_` — Stack Process Class (`SPC`)

The stack grows downward.

| Opcode | Mnemonic | Operands | Operation |
| :--- | :--- | :--- | :--- |
| `0x50` | `PUSHB` | `SO` | `SP -= 1`; `MEM[SP].B <- (Byte)Source` |
| `0x51` | `PUSHW` | `SO` | `SP -= 2`; `MEM[SP].W <- (Word)Source` |
| `0x52` | `POPB` | `DO` | `(Byte)Dest <- MEM[SP].B`; `SP += 1` |
| `0x53` | `POPW` | `DO` | `(Word)Dest <- MEM[SP].W`; `SP += 2` |
| `0x54` | `PUSHA` | None | Push `D0..BPH` (registers `0..11`, 24 bytes total) |
| `0x55` | `POPA` | None | Pop `BPH..D0` (registers `11..0`, 24 bytes total) |
| `0x56` | `PUSHF` | None | `SP -= 1`; `MEM[SP].B <- F` |
| `0x57` | `POPF` | None | `F <- MEM[SP].B`; `SP += 1` |

---

### `0x6_` — Flag Process Class (`FPC`)

`SEQ`–`SLT` take a raw register index byte (`regidx`, not a `DO` descriptor) and write `1` or `0` to `registers[regidx]`.

| Opcode | Mnemonic | Operands | Operation |
| :--- | :--- | :--- | :--- |
| `0x60` | `SEC` | None | `C <- 1` |
| `0x61` | `CLC` | None | `C <- 0` |
| `0x62` | `SEZ` | None | `Z <- 1` |
| `0x63` | `CLZ` | None | `Z <- 0` |
| `0x64` | `SEN` | None | `N <- 1` |
| `0x65` | `CLN` | None | `N <- 0` |
| `0x66` | `SEV` | None | `V <- 1` |
| `0x67` | `CLV` | None | `V <- 0` |
| `0x68` | `SEQ` | `regidx` | `Reg <- (Z == 1)` |
| `0x69` | `SNE` | `regidx` | `Reg <- (Z == 0)` |
| `0x6A` | `SGE` | `regidx` | `Reg <- ((N ^ V) == 0)` |
| `0x6B` | `SGT` | `regidx` | `Reg <- ((N ^ V) == 0 && Z == 0)` |
| `0x6C` | `SLE` | `regidx` | `Reg <- ((N ^ V) == 1 \|\| Z == 1)` |
| `0x6D` | `SLT` | `regidx` | `Reg <- ((N ^ V) == 1)` |

---

### `0x7_` — Privileged Process Class (`PPC`)

Requires Supervisor Mode (`FLAG_S == 1`). If executed in user mode (`FLAG_S == 0`), calls `Interrupt(0xFF)`.

| Opcode | Mnemonic | Operands | Operation |
| :--- | :--- | :--- | :--- |
| `0x70` | `INT` | `imm8` | `SP -= 4`; `MEM[SP] <- (F << 24) \| PC`; `PC <- [IT + (imm8 * 4)]` |
| `0x71` | `IRET` | None | `F <- MEM[SP] >> 24`; `PC <- MEM[SP] & 0xFFFFFF`; `SP += 4` |
| `0x72` | `SITB` | None | `IT <- (A0:A1) & 0xFFFFFF` |
| `0x73` | `STTB` | None | `TT <- (A0:A1) & 0xFFFFFF` |
| `0x74` | `GITB` | None | `A0:A1 <- IT` |
| `0x75` | `GTTB` | None | `A0:A1 <- TT` |
| `0x76` | `SEI` | None | `I <- 1` |
| `0x77` | `CLI` | None | `I <- 0` |
| `0x78` | `HALT` | None | `Halt = true` (waits for hardware interrupt) |
| `0x79` | `SES` | None | `S <- 1` |
| `0x7A` | `CLS` | None | `S <- 0` |

**`Interrupt(idx, hd)`:** reads a 24-bit vector from `IT + idx * 4`, pushes `(F << 24) | PC` as 4 bytes, and sets `PC` to the vector. Hardware interrupts (`hd = true`) are ignored when `FLAG_I == 0`. `INT` calls `Interrupt(idx, false)` and is therefore not maskable by `FLAG_I`.

---

### `0x8_` — Relative Branch Process Class (`BRAPC`)

All `BRAPC` instructions read a 24-bit signed offset via `SO` (sign-extended from bit 23) and add it to `PC`: `PC = (PC + off) & 0xFFFFFF`.

| Opcode | Mnemonic | Operands | Condition / Operation |
| :--- | :--- | :--- | :--- |
| `0x80` | `BRA` | `SO` | Unconditional relative branch |
| `0x81` | `BCS` | `SO` | Branch if `C == 1` |
| `0x82` | `BCC` | `SO` | Branch if `C == 0` |
| `0x83` | `BZS` | `SO` | Branch if `Z == 1` |
| `0x84` | `BZC` | `SO` | Branch if `Z == 0` |
| `0x85` | `BNS` | `SO` | Branch if `N == 1` |
| `0x86` | `BNC` | `SO` | Branch if `N == 0` |
| `0x87` | `BVS` | `SO` | Branch if `V == 1` |
| `0x88` | `BVC` | `SO` | Branch if `V == 0` |
| `0x89` | `BGE` | `SO` | Signed `>=` (`(N ^ V) == 0`) |
| `0x8A` | `BGT` | `SO` | Signed `>` (`(N ^ V) == 0 && Z == 0`) |
| `0x8B` | `BLE` | `SO` | Signed `<=` (`(N ^ V) == 1 \|\| Z == 1`) |
| `0x8C` | `BLT` | `SO` | Signed `<` (`(N ^ V) == 1`) |
| `0x8D` | `BSR` | `SO` | `SP -= 4`; `MEM[SP] <- PC`; `PC <- (PC + off) & 0xFFFFFF` |
