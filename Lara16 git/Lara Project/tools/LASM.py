"""
Lara Assembler (LASM) - cpu.cpp Fetch() ve Off() Sıralamasıyla Tam Uyumlu
Bayt Sırası: [Opcode] -> [DO (varsa)] -> [SO (varsa)] -> [Dest Data + Off] -> [Source Data + Off]
Desteklenen Yönergeler:
  - ORG: Adres konumunu değiştirir (Örn: ORG 0x7C00)
  - EQU: Sabit tanımlar (Örn: TTY EQU 0xE00000)
  - Veri/Buffer: DC.B, DC.W, DC.L, ASCII, ASCIIZ, DS.B vb.
  - Donanım Offset Modları:
      * Nopoff     (0): [0x001000], [ETIKET+2] (statik), [A0:A1]
      * Imm16      (1): [0x000108 + 0x0A01], [A0:A1 + 10], [ETIKET + #10], [PCH:PCL + PC(ETIKET)]
      * RegA       (2): [0x000108 + D0], [ETIKET + D0], [A0:A1 + D0]
      * $Imm24W    (3): [0x000108 + [0x002000]], [A0:A1 + [ETIKET]]
      * $regAregAW (4): [0x000108 + [A2:A3]], [A0:A1 + [BPH:BPL]]
"""

import os
import sys
import argparse
import re
from enum import IntEnum
from dataclasses import dataclass, field
from typing import List, Dict, Optional, Tuple


# ==================== ISA TANIMLARI ====================

class Family(IntEnum):
    CPC = 0x0; DPC = 0x1; APC = 0x2; JPC = 0x3
    BPC = 0x4; SPC = 0x5; FPC = 0x6; PPC = 0x7
    BRAPC = 0x8

class DPCMod(IntEnum):
    MOVB = 0x0; MOVW = 0x1; MOVL = 0x2; LEA = 0x3
    
class FPCMod(IntEnum):
    SEC = 0x0; CLC = 0x1; SEZ = 0x2; CLZ = 0x3
    SEN = 0x4; CLN = 0x5; SEV = 0x6; CLV = 0x7
    SEQ = 0x8; SNE = 0x9; SGE = 0xA; SGT = 0xB
    SLE = 0xC; SLT = 0xD

class APCMod(IntEnum):
    ADDB = 0x0; ADDW = 0x1; ADCB = 0x2; ADCW = 0x3
    SUBB = 0x4; SUBW = 0x5; SBCB = 0x6; SBCW = 0x7
    MULW = 0x8; DIVW = 0x9; CMPB = 0xA; CMPW = 0xB
    CLRW = 0xC; INCW = 0xD; DECW = 0xE; NEGW = 0xF

class JPCMod(IntEnum):
    JMP  = 0x0; JCS  = 0x1; JCC  = 0x2; JZS  = 0x3
    JZC  = 0x4; JNS  = 0x5; JNC  = 0x6; JVS  = 0x7
    JVC  = 0x8; JGE  = 0x9; JGT  = 0xA; JLE  = 0xB
    JLT  = 0xC; CALL = 0xD; RET  = 0xE

class BRAPCMod(IntEnum):
    BRA  = 0x0; BCS  = 0x1; BCC  = 0x2; BZS  = 0x3
    BZC  = 0x4; BNS  = 0x5; BNC  = 0x6; BVS  = 0x7
    BVC  = 0x8; BGE  = 0x9; BGT  = 0xA; BLE  = 0xB
    BLT  = 0xC; BSR  = 0xD

class BPCMod(IntEnum):
    ANDB = 0x0; ANDW = 0x1; ORB  = 0x2; ORW  = 0x3
    XORB = 0x4; XORW = 0x5; NOTB = 0x6; NOTW = 0x7
    SHLB = 0x8; SHLW = 0x9; SHRB = 0xA; SHRW = 0xB
    ROLB = 0xC; ROLW = 0xD; RORB = 0xE; RORW = 0xF

class SPCMod(IntEnum):
    PUSHB = 0x0; PUSHW = 0x1; POPB = 0x2; POPW = 0x3
    PUSHA = 0x4; POPA  = 0x5; PUSHF = 0x6; POPF  = 0x7

class CPCMod(IntEnum):
    NOP = 0x0; TRAP = 0x1

class PPCMod(IntEnum):
    INT = 0x0; IRET = 0x1; SITB = 0x2; STTB = 0x3; GITB = 0x4; GTTB = 0x5
    SEI = 0x6; CLI  = 0x7; HALT = 0x8

class OffsetMod(IntEnum):
    NOPOFF      = 0  # Offset yok
    IMM16       = 1  # + Imm16 (2 byte)
    REGA        = 2  # + RegA (1 byte)
    MEM_IMM24W  = 3  # + [Imm24] (3 byte)
    MEM_REGPAIR = 4  # + [Reg:Reg] (1 byte)

REGISTERS: Dict[str, int] = {
    'D0': 0, 'D1': 1, 'D2': 2, 'D3': 3,
    'A0': 4, 'A1': 5, 'A2': 6, 'A3': 7,
    'IX': 8, 'IY': 9,
    'BPL': 10, 'BPH': 11,
    'SPL': 12, 'SPH': 13,
    'PCL': 14, 'PCH': 15,
}

@dataclass
class InsDef:
    mnemonic: str
    family: int
    mod: int
    has_dest: bool = False
    has_source: bool = False
    raw_imm8: bool = False

INSTRUCTIONS: Dict[str, InsDef] = {
    'MOV.B': InsDef('MOV.B', Family.DPC, DPCMod.MOVB, True, True),
    'MOV.W': InsDef('MOV.W', Family.DPC, DPCMod.MOVW, True, True),
    'MOV.L': InsDef('MOV.L', Family.DPC, DPCMod.MOVL, True, True),
    'LEA': InsDef('LEA', Family.DPC, DPCMod.LEA, True, True),
    'ADD.B': InsDef('ADD.B', Family.APC, APCMod.ADDB, True, True),
    'ADD.W': InsDef('ADD.W', Family.APC, APCMod.ADDW, True, True),
    'ADC.B': InsDef('ADC.B', Family.APC, APCMod.ADCB, True, True),
    'ADC.W': InsDef('ADC.W', Family.APC, APCMod.ADCW, True, True),
    'SUB.B': InsDef('SUB.B', Family.APC, APCMod.SUBB, True, True),
    'SUB.W': InsDef('SUB.W', Family.APC, APCMod.SUBW, True, True),
    'SBC.B': InsDef('SBC.B', Family.APC, APCMod.SBCB, True, True),
    'SBC.W': InsDef('SBC.W', Family.APC, APCMod.SBCW, True, True),
    'MUL.W': InsDef('MUL.W', Family.APC, APCMod.MULW, True, True),
    'DIV.W': InsDef('DIV.W', Family.APC, APCMod.DIVW, True, True),
    'CMP.B': InsDef('CMP.B', Family.APC, APCMod.CMPB, True, True),
    'CMP.W': InsDef('CMP.W', Family.APC, APCMod.CMPW, True, True),
    'CLR.W': InsDef('CLR.W', Family.APC, APCMod.CLRW, True, False),
    'INC.W': InsDef('INC.W', Family.APC, APCMod.INCW, True, False),
    'DEC.W': InsDef('DEC.W', Family.APC, APCMod.DECW, True, False),
    'NEG.W': InsDef('NEG.W', Family.APC, APCMod.NEGW, True, False),
    'JMP':  InsDef('JMP',  Family.JPC, JPCMod.JMP,  False, True),
    'JCS':  InsDef('JCS',  Family.JPC, JPCMod.JCS,  False, True),
    'JCC':  InsDef('JCC',  Family.JPC, JPCMod.JCC,  False, True),
    'JZS':  InsDef('JZS',  Family.JPC, JPCMod.JZS,  False, True),
    'JZC':  InsDef('JZC',  Family.JPC, JPCMod.JZC,  False, True),
    'JNS':  InsDef('JNS',  Family.JPC, JPCMod.JNS,  False, True),
    'JNC':  InsDef('JNC',  Family.JPC, JPCMod.JNC,  False, True),
    'JVS':  InsDef('JVS',  Family.JPC, JPCMod.JVS,  False, True),
    'JVC':  InsDef('JVC',  Family.JPC, JPCMod.JVC,  False, True),
    'JGE':  InsDef('JGE',  Family.JPC, JPCMod.JGE,  False, True),
    'JGT':  InsDef('JGT',  Family.JPC, JPCMod.JGT,  False, True),
    'JLE':  InsDef('JLE',  Family.JPC, JPCMod.JLE,  False, True),
    'JLT':  InsDef('JLT',  Family.JPC, JPCMod.JLT,  False, True),
    'CALL': InsDef('CALL', Family.JPC, JPCMod.CALL, False, True),
    'RET':  InsDef('RET',  Family.JPC, JPCMod.RET,  False, False),
    'BRA':  InsDef('BRA',  Family.BRAPC, BRAPCMod.BRA, False, True),
    'BCS':  InsDef('BCS',  Family.BRAPC, BRAPCMod.BCS, False, True),
    'BCC':  InsDef('BCC',  Family.BRAPC, BRAPCMod.BCC, False, True),
    'BZS':  InsDef('BZS',  Family.BRAPC, BRAPCMod.BZS, False, True),
    'BEQ':  InsDef('BEQ',  Family.BRAPC, BRAPCMod.BZS, False, True),
    'BZC':  InsDef('BZC',  Family.BRAPC, BRAPCMod.BZC, False, True),
    'BNE':  InsDef('BNE',  Family.BRAPC, BRAPCMod.BZC, False, True),
    'BNS':  InsDef('BNS',  Family.BRAPC, BRAPCMod.BNS, False, True),
    'BNC':  InsDef('BNC',  Family.BRAPC, BRAPCMod.BNC, False, True),
    'BVS':  InsDef('BVS',  Family.BRAPC, BRAPCMod.BVS, False, True),
    'BVC':  InsDef('BVC',  Family.BRAPC, BRAPCMod.BVC, False, True),
    'BGE':  InsDef('BGE',  Family.BRAPC, BRAPCMod.BGE, False, True),
    'BGT':  InsDef('BGT',  Family.BRAPC, BRAPCMod.BGT, False, True),
    'BLE':  InsDef('BLE',  Family.BRAPC, BRAPCMod.BLE, False, True),
    'BLT':  InsDef('BLT',  Family.BRAPC, BRAPCMod.BLT, False, True),
    'BSR':  InsDef('BSR',  Family.BRAPC, BRAPCMod.BSR, False, True),
    'PUSH.B': InsDef('PUSH.B', Family.SPC, SPCMod.PUSHB, False, True),
    'PUSH.W': InsDef('PUSH.W', Family.SPC, SPCMod.PUSHW,  False, True),
    'POP.B': InsDef('POP.B', Family.SPC, SPCMod.POPB, True),
    'POP.W': InsDef('POP.W', Family.SPC, SPCMod.POPW, True),
    'PUSHA':  InsDef('PUSHA',  Family.SPC, SPCMod.PUSHA, False, False),
    'POPA':   InsDef('POPA',   Family.SPC, SPCMod.POPA,  False, False),
    'PUSHF':  InsDef('PUSHF',  Family.SPC, SPCMod.PUSHF, False, False),
    'POPF':   InsDef('POPF',   Family.SPC, SPCMod.POPF,  False, False),
    'NOP':  InsDef('NOP',  Family.CPC, CPCMod.NOP,  False, False),
    'TRAP': InsDef('TRAP', Family.CPC, CPCMod.TRAP, False, False, raw_imm8=True),
    'INT':  InsDef('INT',  Family.PPC, PPCMod.INT,  False, False, raw_imm8=True),
    'IRET': InsDef('IRET', Family.PPC, PPCMod.IRET, False, False),
    'SEI':  InsDef('SEI',  Family.PPC, PPCMod.SEI,  False, False),
    'CLI':  InsDef('CLI',  Family.PPC, PPCMod.CLI,  False, False),
    'HALT': InsDef('HALT', Family.PPC, PPCMod.HALT, False, False),
    'STTB': InsDef('STTB', Family.PPC, PPCMod.STTB, False, False),
    'SITB': InsDef('SITB', Family.PPC, PPCMod.SITB, False, False),    
    'GTTB': InsDef('GTTB', Family.PPC, PPCMod.GTTB, False, False),
    'GITB': InsDef('GITB', Family.PPC, PPCMod.GITB, False, False),
    'AND.B': InsDef('AND.B', Family.BPC, BPCMod.ANDB, True, True),
    'AND.W': InsDef('AND.W', Family.BPC, BPCMod.ANDW, True, True),
    'OR.B':  InsDef('OR.B',  Family.BPC, BPCMod.ORB,  True, True),
    'OR.W':  InsDef('OR.W',  Family.BPC, BPCMod.ORW,  True, True),
    'XOR.B': InsDef('XOR.B', Family.BPC, BPCMod.XORB, True, True),
    'XOR.W': InsDef('XOR.W', Family.BPC, BPCMod.XORW, True, True),
    'NOT.B': InsDef('NOT.B', Family.BPC, BPCMod.NOTB, True, False),
    'NOT.W': InsDef('NOT.W', Family.BPC, BPCMod.NOTW, True, False),
    'SHL.B': InsDef('SHL.B', Family.BPC, BPCMod.SHLB, True, True),
    'SHL.W': InsDef('SHL.W', Family.BPC, BPCMod.SHLW, True, True),
    'SHR.B': InsDef('SHR.B', Family.BPC, BPCMod.SHRB, True, True),
    'SHR.W': InsDef('SHR.W', Family.BPC, BPCMod.SHRW, True, True),
    'ROL.B': InsDef('ROL.B', Family.BPC, BPCMod.ROLB, True, True),
    'ROL.W': InsDef('ROL.W', Family.BPC, BPCMod.ROLW, True, True),
    'ROR.B': InsDef('ROR.B', Family.BPC, BPCMod.RORB, True, True),
    'ROR.W': InsDef('ROR.W', Family.BPC, BPCMod.RORW, True, True),
    'SEC':   InsDef('SEC',   Family.FPC, FPCMod.SEC,  False, False),
    'CLC':   InsDef('CLC',   Family.FPC, FPCMod.CLC,  False, False),
    'SEZ':   InsDef('SEZ',   Family.FPC, FPCMod.SEZ,  False, False),
    'CLZ':   InsDef('CLZ',   Family.FPC, FPCMod.CLZ,  False, False),
    'SEN':   InsDef('SEN',   Family.FPC, FPCMod.SEN,  False, False),
    'CLN':   InsDef('CLN',   Family.FPC, FPCMod.CLN,  False, False),
    'SEV':   InsDef('SEV',   Family.FPC, FPCMod.SEV,  False, False),
    'CLV':   InsDef('CLV',   Family.FPC, FPCMod.CLV,  False, False),
    'SEQ':   InsDef('SEQ',   Family.FPC, FPCMod.SEQ,  False, False, raw_imm8=True),
    'SNE':   InsDef('SNE',   Family.FPC, FPCMod.SNE,  False, False, raw_imm8=True),
    'SLT':   InsDef('SLT',   Family.FPC, FPCMod.SLT,  False, False, raw_imm8=True),
    'SLE':   InsDef('SLE',   Family.FPC, FPCMod.SLE,  False, False, raw_imm8=True),
    'SGT':   InsDef('SGT',   Family.FPC, FPCMod.SGT,  False, False, raw_imm8=True),
    'SGE':   InsDef('SGE',   Family.FPC, FPCMod.SGE,  False, False, raw_imm8=True),
}

DATA_DEF_DIRECTIVES: Dict[str, Tuple[int, bool]] = {
    'DC.B': (1, False), 'DB': (1, False), '.BYTE': (1, False),
    'DC.W': (2, False), 'DW': (2, False), '.WORD': (2, False),
    'DC.L': (4, False), 'DL': (4, False), '.LONG': (4, False),
    'ASCII': (1, False), 'ASCIIZ': (1, True), '.ASCIIZ': (1, True),
}

DATA_RES_DIRECTIVES: Dict[str, int] = {
    'DS.B': 1, 'RESB': 1,
    'DS.W': 2, 'RESW': 2,
    'DS.L': 4, 'RESL': 4,
}


# ==================== OPERAND PARSER ====================

class OpType(IntEnum):
    REG = 1          
    REG_PAIR = 2     
    IMM = 3          
    MEM_ADDR = 4     
    MEM_REGPAIR = 5  
    LABEL = 6        

@dataclass
class ParsedOp:
    type: OpType
    val: int = 0
    label_str: str = ""
    offset: int = 0                           # Statik (compile-time) etiket ofseti (örn: _fcb+2)
    is_pc_rel: bool = False                   # Immediate için #PC(etiket) göreceli modu
    hw_off_mod: OffsetMod = OffsetMod.NOPOFF  # Donanım (runtime) offset modu (Off fonksiyonu için)
    hw_off_val: int = 0                       # Donanım offset sayısal/register değeri
    hw_off_label: str = ""                    # Donanım offset etiket adı (varsa)
    hw_off_static_delta: int = 0              # Donanım offset etiketinin statik kayması (örn: + [lbl+2])
    hw_off_is_pc_rel: bool = False            # Donanım offseti için + PC(etiket) göreceli modu
    raw: str = ""

class OperandParser:
    # Etiket + opsiyonel aritmetik ofset yakalayan regex (Örn: cc2+10, _fcb-2, main)
    LABEL_EXPR_RE = re.compile(r'^([a-zA-Z_][a-zA-Z0-9_]*)\s*([+-]\s*(?:0x[0-9a-fA-F]+|0b[01]+|\d+))?$')
    IDENT_RE = re.compile(r'^[a-zA-Z_][a-zA-Z0-9_]*$')
    PC_REL_RE = re.compile(r'^PC\s*\(\s*(.+?)\s*\)$', re.IGNORECASE)

    @staticmethod
    def _parse_pc_rel_func(expr: str) -> Optional[Tuple[str, int, bool]]:
        """
        PC(etiket), PC(etiket + delta) veya PC(sabit) ifadelerini ayrıştırır.
        Dönüş: (label_str, offset_or_val, is_label)
        """
        m = OperandParser.PC_REL_RE.match(expr.strip())
        if not m:
            return None
        inner = m.group(1).strip()
        lbl_info = OperandParser._split_label_expr(inner)
        if lbl_info:
            lbl, delta = lbl_info
            return lbl, delta, True
        val = OperandParser._parse_num(inner)
        return "", val, False

    @staticmethod
    def _split_label_expr(expr: str) -> Optional[Tuple[str, int]]:
        m = OperandParser.LABEL_EXPR_RE.match(expr.strip())
        if not m:
            return None
        lbl = m.group(1)
        if lbl.upper() in REGISTERS:
            return None
        off_str = m.group(2)
        offset = 0
        if off_str:
            off_str = off_str.replace(" ", "")
            offset = int(off_str, 0)
        return lbl, offset

    @staticmethod
    def _split_top_level_plus(expr: str) -> Optional[Tuple[str, str]]:
        """Köşeli parantez ve parantez derinliği 0 iken ilk '+' operatöründen ikiye böler."""
        sq_depth = 0
        paren_depth = 0
        for i, ch in enumerate(expr):
            if ch == '[':
                sq_depth += 1
            elif ch == ']':
                sq_depth -= 1
            elif ch == '(':
                paren_depth += 1
            elif ch == ')':
                paren_depth -= 1
            elif ch == '+' and sq_depth == 0 and paren_depth == 0:
                left = expr[:i].strip()
                right = expr[i+1:].strip()
                if left and right:
                    return left, right
        return None

    @staticmethod
    def _parse_hw_offset(rhs: str) -> Tuple[OffsetMod, int, str, int, bool]:
        """+ işaretinin sağındaki donanım offset ifadesini (PC(lbl), Imm16, RegA, [Imm24], [Reg:Reg]) çözer."""
        rhs = rhs.strip()
        if rhs.startswith('#'):
            rhs = rhs[1:].strip()

        # 0) PC-Relative Offset: + PC(ETIKET) veya + PC(ETIKET + 2)
        pc_rel = OperandParser._parse_pc_rel_func(rhs)
        if pc_rel is not None:
            lbl, delta, is_lbl = pc_rel
            if is_lbl:
                return OffsetMod.IMM16, 0, lbl, delta, True
            return OffsetMod.IMM16, delta & 0xFFFF, "", 0, False

        # 1) Dolaylı Bellek Offseti: + [0x002000], + [ETIKET], + [A2:A3]
        if rhs.startswith('[') and rhs.endswith(']'):
            inner = rhs[1:-1].strip()
            if ':' in inner:
                parts = inner.split(':')
                if len(parts) == 2:
                    rh, rl = parts[0].strip().upper(), parts[1].strip().upper()
                    if rh in REGISTERS and rl in REGISTERS:
                        return OffsetMod.MEM_REGPAIR, (REGISTERS[rh] << 4) | REGISTERS[rl], "", 0, False
                raise ValueError(f"Geçersiz dolaylı offset register çifti: {rhs}")
            else:
                lbl_info = OperandParser._split_label_expr(inner)
                if lbl_info:
                    lbl, delta = lbl_info
                    return OffsetMod.MEM_IMM24W, 0, lbl, delta, False
                addr = OperandParser._parse_num(inner)
                return OffsetMod.MEM_IMM24W, addr & 0xFFFFFF, "", 0, False

        # 2) Register Offseti: + D0, + IX vb.
        if rhs.upper() in REGISTERS:
            return OffsetMod.REGA, REGISTERS[rhs.upper()], "", 0, False

        # 3) Etiket/Sabit Offseti (Imm16): + #ETIKET veya + SABIT
        lbl_info = OperandParser._split_label_expr(rhs)
        if lbl_info:
            lbl, delta = lbl_info
            return OffsetMod.IMM16, 0, lbl, delta, False

        # 4) Doğrudan Sayısal Imm16 Offseti: + 0x0A01, + 10
        val = OperandParser._parse_num(rhs)
        return OffsetMod.IMM16, val & 0xFFFF, "", 0, False

    @staticmethod
    def parse(token: str, symbols: Optional[Dict[str, int]] = None) -> ParsedOp:
        if symbols is None:
            symbols = {}
        token = token.strip()
        if not token:
            raise ValueError("Boş operand")

        # 1) Reg:Reg Çifti (Örn: D1:D2, SPH:SPL, PCH:PCL)
        if ':' in token and not token.startswith('['):
            parts = token.split(':')
            if len(parts) == 2:
                rh, rl = parts[0].strip().upper(), parts[1].strip().upper()
                if rh in REGISTERS and rl in REGISTERS:
                    return ParsedOp(OpType.REG_PAIR, (REGISTERS[rh] << 4) | REGISTERS[rl], raw=token)
            raise ValueError(f"Geçersiz register çifti: {token}")

        # 2) Tekil Register
        if token.upper() in REGISTERS:
            return ParsedOp(OpType.REG, REGISTERS[token.upper()], raw=token)

        # 3) Immediate (#) -> #10, #ETIKET, #cc2+10 veya #PC(ETIKET)
        if token.startswith('#'):
            inner = token[1:].strip()
            pc_rel = OperandParser._parse_pc_rel_func(inner)
            if pc_rel is not None:
                lbl, delta, is_lbl = pc_rel
                if is_lbl:
                    return ParsedOp(OpType.LABEL, label_str=lbl, offset=delta, is_pc_rel=True, raw=token)
                return ParsedOp(OpType.IMM, delta, raw=token)
            lbl_info = OperandParser._split_label_expr(inner)
            if lbl_info:
                lbl, off = lbl_info
                return ParsedOp(OpType.LABEL, label_str=lbl, offset=off, raw=token)
            return ParsedOp(OpType.IMM, OperandParser._parse_num(inner), raw=token)

        # 4) Bellek [...] -> [0xE00000], [_fcb+2], [base + IX + 1], [base + 1 + IX], [A0:A1 + D0]
        if token.startswith('[') and token.endswith(']'):
            inner = token[1:-1].strip()
            
            # Köşeli parantez veya normal parantez dışındaki tüm '+' işaretlerinden parçala
            parts = []
            curr = []
            sq_depth = 0
            paren_depth = 0
            for ch in inner:
                if ch == '[':
                    sq_depth += 1
                    curr.append(ch)
                elif ch == ']':
                    sq_depth -= 1
                    curr.append(ch)
                elif ch == '(':
                    paren_depth += 1
                    curr.append(ch)
                elif ch == ')':
                    paren_depth -= 1
                    curr.append(ch)
                elif ch == '+' and sq_depth == 0 and paren_depth == 0:
                    parts.append("".join(curr).strip())
                    curr = []
                else:
                    curr.append(ch)
            parts.append("".join(curr).strip())

             # Birden fazla terim varsa (Örn: [base + IX + 1], [base + 2 + IX], [A2:A3 + 1])
            if len(parts) > 1:
                base_str = parts[0]
                is_reg_pair_base = (':' in base_str)
                static_delta = 0
                hw_rhs_candidates = []

                for p in parts[1:]:
                    # Taban Reg:Reg DEĞİLSE ve terim saf sayıysa statik kaydırmaya ekle
                    if not is_reg_pair_base and not p.startswith('#'):
                        try:
                            static_delta += OperandParser._parse_num(p)
                            continue
                        except ValueError:
                            pass
                    hw_rhs_candidates.append(p)

                if len(hw_rhs_candidates) > 1:
                    raise ValueError(f"Aynı anda birden fazla donanım ofseti kullanılamaz: {token}")

                # Eğer geriye donanım ofseti kalmadıysa (Örn: [ETIKET + 2]) -> Statik adres (NOPOFF)
                if not hw_rhs_candidates:
                    lbl_info = OperandParser._split_label_expr(base_str)
                    if lbl_info:
                        lbl, base_off = lbl_info
                        return ParsedOp(OpType.MEM_ADDR, 0, label_str=lbl, offset=base_off + static_delta, raw=token)
                    addr = OperandParser._parse_num(base_str)
                    return ParsedOp(OpType.MEM_ADDR, (addr + static_delta) & 0xFFFFFF, raw=token)

                # Donanım ofseti varsa ayrıştır
                hw_mod, hw_val, hw_lbl, hw_delta, hw_is_pc = OperandParser._parse_hw_offset(hw_rhs_candidates[0])

                if is_reg_pair_base:
                    r_parts = base_str.split(':')
                    if len(r_parts) != 2:
                        raise ValueError(f"Geçersiz bellek register çifti: {token}")
                    rh, rl = r_parts[0].strip().upper(), r_parts[1].strip().upper()
                    if rh not in REGISTERS or rl not in REGISTERS:
                        raise ValueError(f"Geçersiz bellek register çifti: {token}")
                    return ParsedOp(
                        OpType.MEM_REGPAIR,
                        val=(REGISTERS[rh] << 4) | REGISTERS[rl],
                        hw_off_mod=hw_mod, hw_off_val=hw_val,
                        hw_off_label=hw_lbl, hw_off_static_delta=hw_delta,
                        hw_off_is_pc_rel=hw_is_pc,
                        raw=token
                    )
                else:
                    lbl_info = OperandParser._split_label_expr(base_str)
                    if lbl_info:
                        lbl, base_off = lbl_info
                        return ParsedOp(
                            OpType.MEM_ADDR, 0, label_str=lbl, offset=base_off + static_delta,
                            hw_off_mod=hw_mod, hw_off_val=hw_val,
                            hw_off_label=hw_lbl, hw_off_static_delta=hw_delta,
                            hw_off_is_pc_rel=hw_is_pc,
                            raw=token
                        )
                    else:
                        addr = OperandParser._parse_num(base_str)
                        return ParsedOp(
                            OpType.MEM_ADDR, (addr + static_delta) & 0xFFFFFF,
                            hw_off_mod=hw_mod, hw_off_val=hw_val,
                            hw_off_label=hw_lbl, hw_off_static_delta=hw_delta,
                            hw_off_is_pc_rel=hw_is_pc,
                            raw=token
                        )

            # '+' içermeyen tek terimli standart bellek ifadeleri ([A0:A1], [0x1000], [_fcb-2])
            if ':' in inner:
                parts = inner.split(':')
                rh, rl = parts[0].strip().upper(), parts[1].strip().upper()
                if rh not in REGISTERS or rl not in REGISTERS:
                    raise ValueError(f"Geçersiz bellek register çifti: {token}")
                return ParsedOp(OpType.MEM_REGPAIR, (REGISTERS[rh] << 4) | REGISTERS[rl], raw=token)
            else:
                lbl_info = OperandParser._split_label_expr(inner)
                if lbl_info:
                    lbl, off = lbl_info
                    return ParsedOp(OpType.MEM_ADDR, 0, label_str=lbl, offset=off, raw=token)
                else:
                    addr = OperandParser._parse_num(inner)
                    return ParsedOp(OpType.MEM_ADDR, addr & 0xFFFFFF, raw=token)


        # 5) Doğrudan Etiket veya Etiket+Ofset (JMP cc2+4, BRA _L1 vb.)
        lbl_info = OperandParser._split_label_expr(token)
        if lbl_info:
            lbl, off = lbl_info
            return ParsedOp(OpType.LABEL, label_str=lbl, offset=off, raw=token)

        # 6) Doğrudan Sayı
        try:
            return ParsedOp(OpType.IMM, OperandParser._parse_num(token), raw=token)
        except ValueError:
            raise ValueError(f"Tanımsız operand: '{token}'")

    @staticmethod
    def _parse_num(s: str) -> int:
        s = s.strip()
        if s.startswith("'") and s.endswith("'") and len(s) >= 3:
            inner = s[1:-1]
            if inner.startswith('\\') and len(inner) == 2:
                esc = {'n': 10, 'r': 13, 't': 9, '0': 0, '\\': 92, "'": 39}
                if inner[1] in esc:
                    return esc[inner[1]]
            if len(inner) == 1:
                return ord(inner)
        return int(s, 0)


# ==================== ASSEMBLER ====================

@dataclass
class LineInfo:
    line_no: int
    address: int
    size: int
    label: Optional[str]
    mnemonic: Optional[str]
    operands: List[ParsedOp] = field(default_factory=list)
    raw_tokens: List[str] = field(default_factory=list)
    raw: str = ""
    is_org: bool = False
    org_addr: int = 0

class Assembler:
    def __init__(self, start_address: int = 0):
        self.start_address = start_address
        self.lines: List[LineInfo] = []
        self.labels: Dict[str, int] = {}

    @staticmethod
    def split_data_section(source: str) -> Tuple[str, str]:
        code_lines: List[str] = []
        data_lines: List[str] = []
        in_data = False

        for line in source.splitlines():
            clean = Assembler._strip_comments(line).strip()
            if not in_data and (clean == "_data:" or clean.startswith("_data:")):
                in_data = True
                rest = clean[len("_data:"):].strip()
                if rest:
                    data_lines.append(rest)
                continue

            if not in_data:
                code_lines.append(line)
            else:
                data_lines.append(line)

        code_text = "\n".join(code_lines) + ("\n" if code_lines else "")
        data_text = "\n".join(data_lines) + ("\n" if data_lines else "")
        return code_text, data_text

    def assemble(self, source: str) -> bytearray:
        self._pass1(source.splitlines())
        return self._pass2()

    def scan(self, source: str) -> Tuple[int, List[str], Dict[str, int]]:
        total_size = self._pass1(source.splitlines())
        missing_labels: List[str] = []

        def is_internal(lbl: str) -> bool:
            clean = lbl.strip()
            return clean.startswith('_') or clean.startswith('.')

        def add_missing(lbl: str):
            if lbl and not is_internal(lbl) and lbl not in self.labels and lbl not in missing_labels:
                missing_labels.append(lbl)

        for li in self.lines:
            if not li.mnemonic or li.is_org:
                continue

            if li.mnemonic in DATA_DEF_DIRECTIVES:
                for tok in li.raw_tokens:
                    if not (tok.startswith('"') and tok.endswith('"') and len(tok) >= 2):
                        clean_tok = tok[1:] if tok.startswith('#') else tok
                        lbl_info = OperandParser._split_label_expr(clean_tok)
                        if lbl_info:
                            add_missing(lbl_info[0])
                continue

            for op in li.operands:
                if op.label_str:
                    add_missing(op.label_str)
                if op.hw_off_label:
                    add_missing(op.hw_off_label)

        defined_labels = {
            lbl: (addr - self.start_address)
            for lbl, addr in self.labels.items()
            if not is_internal(lbl)
        }

        return total_size, missing_labels, defined_labels

    @staticmethod
    def _strip_comments(line: str) -> str:
        in_str = None
        i = 0
        while i < len(line):
            c = line[i]
            if in_str:
                if c == '\\':
                    i += 2
                    continue
                if c == in_str:
                    in_str = None
            else:
                if c in ('"', "'"):
                    in_str = c
                elif c == ';':
                    return line[:i]
                elif c == '/' and i + 1 < len(line) and line[i + 1] == '/':
                    return line[:i]
            i += 1
        return line

    @staticmethod
    def _split_csv_quotes(text: str) -> List[str]:
        ops = []
        curr = []
        in_str = None
        i = 0
        while i < len(text):
            c = text[i]
            if in_str:
                if c == '\\' and i + 1 < len(text):
                    curr.append(c)
                    curr.append(text[i + 1])
                    i += 2
                    continue
                elif c == in_str:
                    in_str = None
                curr.append(c)
            else:
                if c in ('"', "'"):
                    in_str = c
                    curr.append(c)
                elif c == ',':
                    val = "".join(curr).strip()
                    if val:
                        ops.append(val)
                    curr = []
                else:
                    curr.append(c)
            i += 1
        val = "".join(curr).strip()
        if val:
            ops.append(val)
        return ops

    def _tokenize(self, text: str) -> List[str]:
        parts = text.split(None, 1)
        if not parts:
            return []
        mnemonic = parts[0].strip()
        if len(parts) == 1:
            return [mnemonic]
        ops = self._split_csv_quotes(parts[1])
        return [mnemonic] + ops

    @staticmethod
    def _unescape_string(s: str) -> bytes:
        out = bytearray()
        i = 0
        esc_map = {'n': 10, 'r': 13, 't': 9, '0': 0, '\\': 92, '"': 34, "'": 39}
        while i < len(s):
            if s[i] == '\\' and i + 1 < len(s):
                nxt = s[i + 1]
                if nxt in esc_map:
                    out.append(esc_map[nxt])
                    i += 2
                elif nxt == 'x' and i + 3 < len(s):
                    out.append(int(s[i + 2:i + 4], 16))
                    i += 4
                else:
                    out.append(ord(nxt))
                    i += 2
            else:
                out.extend(s[i].encode('utf-8'))
                i += 1
        return bytes(out)

    @staticmethod
    def _int_to_be(val: int, unit_size: int) -> bytes:
        if unit_size == 1:
            return bytes([val & 0xFF])
        elif unit_size == 2:
            return bytes([(val >> 8) & 0xFF, val & 0xFF])
        elif unit_size == 4:
            return bytes([(val >> 24) & 0xFF, (val >> 16) & 0xFF, (val >> 8) & 0xFF, val & 0xFF])
        raise ValueError(f"Desteklenmeyen veri boyutu: {unit_size}")

    def _calc_directive_size(self, mnemonic: str, raw_ops: List[str], line_no: int) -> int:
        if mnemonic in DATA_DEF_DIRECTIVES:
            unit_size, add_null = DATA_DEF_DIRECTIVES[mnemonic]
            if not raw_ops:
                raise ValueError(f"Satır {line_no}: '{mnemonic}' en az 1 veri argümanı bekliyor.")
            total = 0
            for tok in raw_ops:
                if tok.startswith('"') and tok.endswith('"') and len(tok) >= 2:
                    total += len(self._unescape_string(tok[1:-1]))
                else:
                    total += unit_size
            if add_null:
                total += 1
            return total
        elif mnemonic in DATA_RES_DIRECTIVES:
            unit_size = DATA_RES_DIRECTIVES[mnemonic]
            if not (1 <= len(raw_ops) <= 2):
                raise ValueError(f"Satır {line_no}: '{mnemonic}' argüman hatası.")
            cnt_tok = raw_ops[0][1:] if raw_ops[0].startswith('#') else raw_ops[0]
            count = self.labels[cnt_tok] if cnt_tok in self.labels else OperandParser._parse_num(cnt_tok)
            return count * unit_size
        return 0

    def _encode_directive_bytes(self, li: LineInfo) -> bytes:
        mnemonic = li.mnemonic
        raw_ops = li.raw_tokens
        if mnemonic in DATA_DEF_DIRECTIVES:
            unit_size, add_null = DATA_DEF_DIRECTIVES[mnemonic]
            out = bytearray()
            for tok in raw_ops:
                if tok.startswith('"') and tok.endswith('"') and len(tok) >= 2:
                    out.extend(self._unescape_string(tok[1:-1]))
                else:
                    clean_tok = tok[1:] if tok.startswith('#') else tok
                    lbl_info = OperandParser._split_label_expr(clean_tok)
                    if lbl_info:
                        lbl, off = lbl_info
                        if lbl not in self.labels:
                            raise ValueError(f"Satır {li.line_no}: Tanımsız etiket '{lbl}'")
                        val = self.labels[lbl] + off
                    else:
                        val = OperandParser._parse_num(clean_tok)
                    out.extend(self._int_to_be(val, unit_size))
            if add_null:
                out.append(0x00)
            return bytes(out)
        elif mnemonic in DATA_RES_DIRECTIVES:
            unit_size = DATA_RES_DIRECTIVES[mnemonic]
            cnt_tok = raw_ops[0][1:] if raw_ops[0].startswith('#') else raw_ops[0]
            count = self.labels[cnt_tok] if cnt_tok in self.labels else OperandParser._parse_num(cnt_tok)
            fill_val = 0
            if len(raw_ops) == 2:
                fill_tok = raw_ops[1][1:] if raw_ops[1].startswith('#') else raw_ops[1]
                fill_val = self.labels[fill_tok] if fill_tok in self.labels else OperandParser._parse_num(fill_tok)
            return self._int_to_be(fill_val, unit_size) * count
        return b""

    @staticmethod
    def _calc_pc_rel16(target: int, inst_addr: int, label_name: str, line_no: int = 0) -> int:
        rel = target - inst_addr
        if rel < -32768 or rel > 32767:
            loc = f"Satır {line_no}: " if line_no else ""
            raise ValueError(f"{loc}PC({label_name}) 16-bit göreceli sınırı aştı ({rel} bayt)")
        return rel & 0xFFFF

    def _encode_hw_offset_bytes(self, op: ParsedOp, inst_addr: int = 0, line_no: int = 0, resolve_labels: bool = True) -> bytes:
        """cpu.cpp Off(U8 offMod) fonksiyonunun beklediği ek byte'ları üretir."""
        mod = op.hw_off_mod
        if mod == OffsetMod.NOPOFF:
            return b""
        elif mod == OffsetMod.IMM16:
            if op.hw_off_label:
                if resolve_labels:
                    target = self.labels.get(op.hw_off_label, 0) + op.hw_off_static_delta
                    val = self._calc_pc_rel16(target, inst_addr, op.hw_off_label, line_no) if op.hw_off_is_pc_rel else target
                else:
                    val = 0
            else:
                val = op.hw_off_val
            val &= 0xFFFF
            return bytes([(val >> 8) & 0xFF, val & 0xFF])
        elif mod == OffsetMod.REGA:
            return bytes([op.hw_off_val & 0xFF])
        elif mod == OffsetMod.MEM_IMM24W:
            addr = (self.labels.get(op.hw_off_label, 0) + op.hw_off_static_delta) if op.hw_off_label else op.hw_off_val
            addr &= 0xFFFFFF
            return bytes([(addr >> 16) & 0xFF, (addr >> 8) & 0xFF, addr & 0xFF])
        elif mod == OffsetMod.MEM_REGPAIR:
            return bytes([op.hw_off_val & 0xFF])
        return b""

    def _encode_dest_parts(self, op: ParsedOp, inst_addr: int = 0, line_no: int = 0, resolve_labels: bool = True) -> Tuple[int, bytes]:
        off_bits = (int(op.hw_off_mod) & 0x07) << 3  # Dest için offMod bitleri: (dest & 0x38) >> 3
        off_bytes = self._encode_hw_offset_bytes(op, inst_addr, line_no, resolve_labels)

        if op.type == OpType.REG:
            return 0x00, bytes([op.val & 0xFF])
        elif op.type == OpType.REG_PAIR:
            return 0x40, bytes([op.val & 0xFF])
        elif op.type == OpType.MEM_ADDR:
            base = self.labels.get(op.label_str, 0) if op.label_str else op.val
            a = (base + op.offset) & 0xFFFFFF
            return 0x80 | off_bits, bytes([(a >> 16) & 0xFF, (a >> 8) & 0xFF, a & 0xFF]) + off_bytes
        elif op.type == OpType.MEM_REGPAIR:
            return 0xC0 | off_bits, bytes([op.val & 0xFF]) + off_bytes
        raise ValueError(f"Hedef (Dest) olarak kullanılamaz: {op.raw}")

    def _encode_source_parts(
        self,
        op: ParsedOp,
        is_jump: bool = False,
        is_branch: bool = False,
        next_pc: int = 0,
        inst_addr: int = 0,
        line_no: int = 0,
        resolve_labels: bool = True
    ) -> Tuple[int, bytes]:
        off_bits = (int(op.hw_off_mod) & 0x07) << 2  # Source için offMod bitleri: (source & 0x1C) >> 2
        off_bytes = self._encode_hw_offset_bytes(op, inst_addr, line_no, resolve_labels)

        if op.type == OpType.REG:
            return 0x00, bytes([op.val & 0x0F])
        elif op.type == OpType.IMM:
            v = op.val
            if is_jump or is_branch or v > 0xFFFF or v < 0:
                v &= 0xFFFFFFFF
                return 0x60, bytes([(v >> 24) & 0xFF, (v >> 16) & 0xFF, (v >> 8) & 0xFF, v & 0xFF])
            elif v <= 0xFF:
                return 0x20, bytes([v & 0xFF])
            else:
                return 0x40, bytes([(v >> 8) & 0xFF, v & 0xFF])
        elif op.type == OpType.MEM_ADDR:
            base = self.labels.get(op.label_str, 0) if op.label_str else op.val
            a = (base + op.offset) & 0xFFFFFF
            return 0x80 | off_bits, bytes([(a >> 16) & 0xFF, (a >> 8) & 0xFF, a & 0xFF]) + off_bytes
        elif op.type == OpType.MEM_REGPAIR:
            return 0xA0 | off_bits, bytes([op.val & 0xFF]) + off_bytes
        elif op.type == OpType.LABEL:
            addr = self.labels.get(op.label_str, 0) + op.offset
            if op.is_pc_rel:
                rel16 = self._calc_pc_rel16(addr, inst_addr, op.label_str, line_no) if resolve_labels else 0
                return 0x40, bytes([(rel16 >> 8) & 0xFF, rel16 & 0xFF])
            if is_branch:
                rel = (addr - next_pc) & 0xFFFFFFFF
                return 0x60, bytes([(rel >> 24) & 0xFF, (rel >> 16) & 0xFF, (rel >> 8) & 0xFF, rel & 0xFF])
            elif is_jump:
                return 0x60, bytes([(addr >> 24) & 0xFF, (addr >> 16) & 0xFF, (addr >> 8) & 0xFF, addr & 0xFF])
            else:
                return 0x40, bytes([(addr >> 8) & 0xFF, addr & 0xFF])
        raise ValueError(f"Kaynak (Source) olarak kullanılamaz: {op.raw}")

    def _pass1(self, raw_lines: List[str]) -> int:
        self.lines.clear()
        self.labels.clear()
        curr_addr = self.start_address
        total_bytes = 0

        for i, line in enumerate(raw_lines, 1):
            clean = self._strip_comments(line).replace('\x00', '').strip()
            if not clean:
                continue

            label = None
            if ':' in clean:
                colon_pos = clean.find(':')
                quote_pos = clean.find('"')
                if quote_pos == -1 or colon_pos < quote_pos:
                    prefix = clean[:colon_pos].strip()
                    if re.match(r'^[a-zA-Z_][a-zA-Z0-9_]*$', prefix):
                        lbl_part, clean = clean.split(':', 1)
                        label = lbl_part.strip()
                        clean = clean.strip()
                        if label in self.labels:
                            raise ValueError(f"Satır {i}: '{label}' etiketi zaten tanımlı!")
                        self.labels[label] = curr_addr

            if not clean:
                self.lines.append(LineInfo(i, curr_addr, 0, label, None, [], [], line))
                continue

            tokens = self._tokenize(clean)
            mnemonic = tokens[0].upper()
            raw_ops = tokens[1:]

            # --- ORG DESTEĞİ ---
            if mnemonic == 'ORG':
                if len(raw_ops) != 1:
                    raise ValueError(f"Satır {i}: ORG yönergesi 1 adres almalıdır (Örn: ORG 0x7C00)")
                new_addr = OperandParser._parse_num(raw_ops[0])
                curr_addr = new_addr
                if label:
                    self.labels[label] = curr_addr
                self.lines.append(LineInfo(i, curr_addr, 0, label, 'ORG', [], raw_ops, line, is_org=True, org_addr=new_addr))
                continue

            # --- EQU DESTEĞİ ---
            if mnemonic == 'EQU':
                if not label or len(raw_ops) != 1:
                    raise ValueError(f"Satır {i}: EQU kullanımı 'ISIM: EQU <değer>' şeklinde olmalı.")
                val_str = raw_ops[0][1:].strip() if raw_ops[0].startswith('#') else raw_ops[0].strip()
                self.labels[label] = self.labels[val_str] if val_str in self.labels else OperandParser._parse_num(val_str)
                continue

            if len(raw_ops) == 1 and raw_ops[0].upper().startswith('EQU'):
                equ_parts = raw_ops[0].split(None, 1)
                if len(equ_parts) == 2 and equ_parts[0].upper() == 'EQU':
                    const_name = tokens[0].strip()
                    val_str = equ_parts[1].strip()
                    val_str = val_str[1:].strip() if val_str.startswith('#') else val_str
                    self.labels[const_name] = self.labels[val_str] if val_str in self.labels else OperandParser._parse_num(val_str)
                    continue

            if mnemonic in DATA_DEF_DIRECTIVES or mnemonic in DATA_RES_DIRECTIVES:
                size = self._calc_directive_size(mnemonic, raw_ops, i)
                self.lines.append(LineInfo(i, curr_addr, size, label, mnemonic, [], raw_ops, line))
                curr_addr += size
                total_bytes += size
                continue

            if mnemonic not in INSTRUCTIONS:
                raise ValueError(f"Satır {i}: Bilinmeyen komut veya yönerge '{mnemonic}'")

            ops = [OperandParser.parse(t, self.labels) for t in raw_ops]
            ins = INSTRUCTIONS[mnemonic]

            expected_ops = (1 if ins.has_dest else 0) + (1 if ins.has_source else 0) + (1 if ins.raw_imm8 else 0)
            if len(ops) != expected_ops:
                raise ValueError(f"Satır {i}: '{mnemonic}' {expected_ops} operand bekliyor, {len(ops)} verildi.")

            size = 1
            if ins.has_dest:
                _, d_extra = self._encode_dest_parts(ops[0], curr_addr, i, resolve_labels=False)
                size += 1 + len(d_extra)
            if ins.has_source:
                s_idx = 1 if ins.has_dest else 0
                is_jmp = (ins.family == Family.JPC)
                is_bra = (ins.family == Family.BRAPC)
                _, s_extra = self._encode_source_parts(ops[s_idx], is_jmp, is_bra, 0, curr_addr, i, resolve_labels=False)
                size += 1 + len(s_extra)
            if ins.raw_imm8:
                size += 1

            self.lines.append(LineInfo(i, curr_addr, size, label, mnemonic, ops, raw_ops, line))
            curr_addr += size
            total_bytes += size

        return total_bytes

    def _validate_op_labels(self, op: ParsedOp, line_no: int):
        if op.label_str and op.label_str not in self.labels:
            raise ValueError(f"Satır {line_no}: Tanımsız etiket '{op.label_str}'")
        if op.hw_off_label and op.hw_off_label not in self.labels:
            raise ValueError(f"Satır {line_no}: Offset içinde tanımsız etiket '{op.hw_off_label}'")

    def _pass2(self) -> bytearray:
        out = bytearray()
        for li in self.lines:
            if not li.mnemonic:
                continue
            if li.is_org:
                continue
            if li.mnemonic in DATA_DEF_DIRECTIVES or li.mnemonic in DATA_RES_DIRECTIVES:
                out.extend(self._encode_directive_bytes(li))
                continue

            ins = INSTRUCTIONS[li.mnemonic]
            opcode = ((ins.family << 4) | ins.mod) & 0xFF
            out.append(opcode)

            do_byte: Optional[int] = None
            so_byte: Optional[int] = None
            dest_data = b""
            src_data = b""

            if ins.has_dest:
                dst_op = li.operands[0]
                self._validate_op_labels(dst_op, li.line_no)
                do_byte, dest_data = self._encode_dest_parts(dst_op, li.address, li.line_no, resolve_labels=True)

            if ins.has_source:
                s_idx = 1 if ins.has_dest else 0
                src_op = li.operands[s_idx]
                self._validate_op_labels(src_op, li.line_no)
                is_jmp = (ins.family == Family.JPC)
                is_bra = (ins.family == Family.BRAPC)
                next_pc = li.address + li.size
                so_byte, src_data = self._encode_source_parts(
                    src_op, is_jmp, is_bra, next_pc, li.address, li.line_no, resolve_labels=True
                )

            if do_byte is not None:
                out.append(do_byte)
            if so_byte is not None:
                out.append(so_byte)

            out.extend(dest_data)
            out.extend(src_data)

            if ins.raw_imm8:
                op = li.operands[0]
                self._validate_op_labels(op, li.line_no)
                op_val = self.labels[op.label_str] if op.label_str else op.val
                out.append(op_val & 0xFF)

        return out


def main():
    parser = argparse.ArgumentParser(description="Lara CPU Assembler")
    parser.add_argument("input", help="Kaynak .asm dosyası")
    parser.add_argument("-o", "--output", help="Binary (.bin) çıktı dosyası")
    parser.add_argument("--cpp", action="store_true", help="C++ çıktısı üret")
    parser.add_argument("--scan", action="store_true", help="Boyut, etiketler ve .data bölümünü .o dosyasına çıkar")
    parser.add_argument("--start-addr", default="0x0", help="Başlangıç adresi")
    args = parser.parse_args()

    start_addr = int(args.start_addr, 0)

    try:
        with open(args.input, 'r', encoding='utf-8') as f:
            raw_source = f.read()

        asm = Assembler(start_address=start_addr)

        if args.scan:
            # _data: ve sonrasını yalnızca --scan modunda ayır
            code_source, data_source = Assembler.split_data_section(raw_source)

            if data_source or "_data:" in raw_source:
                with open(args.input, 'w', encoding='utf-8') as f:
                    f.write(code_source)

            total_size, missing_labels, defined_labels = asm.scan(code_source)
            base_name, _ = os.path.splitext(args.input)
            obj_path = base_name + ".o"
            with open(obj_path, 'w', encoding='utf-8') as f:
                f.write(f"size {total_size}\n")
                f.write(".imports\n")
                for lbl in missing_labels:
                    f.write(f"{lbl}\n")
                f.write(".exports\n")
                for lbl, offset in defined_labels.items():
                    f.write(f"{lbl} {offset}\n")
                f.write(".data\n")
                if data_source:
                    f.write(data_source)
            print(f"[OK] Tarama tamamlandı: {obj_path} ({total_size} byte, {len(missing_labels)} eksik, {len(defined_labels)} tanımlı etiket)")
            return

        # Normal tek-dosya derleme modunda _data: kesilmez, tüm dosya derlenir
        bytecode = asm.assemble(raw_source)
    except Exception as e:
        print(f"[HATA] {e}", file=sys.stderr)
        sys.exit(1)

    print(f"[OK] Derleme başarılı: {len(bytecode)} byte üretildi.")

    if args.output:
        with open(args.output, 'wb') as f:
            f.write(bytecode)
        print(f"[OK] Binary kaydedildi: {args.output}")

    if args.cpp:
        print(f"\n// --- Lara C++ Memory Output ---")
        for i, b in enumerate(bytecode):
            print(f"Memory->write8(0x{asm.start_address + i:06X}, 0b{b:08b});")

if __name__ == "__main__":
    main()