#!/usr/bin/env python3
"""
QVM Disassembler for Quake III Arena QVM v1 bytecode.

The QVM (Quake Virtual Machine) is a simple stack-based VM with:
- 32-bit stack entries
- Opcodes are 1 byte, some followed by a 4-byte (little-endian) parameter
- System calls (trap_*) are invoked via CALL with negative addresses
- Functions start at instruction boundaries referenced by CALL instructions

File format (vmHeader_t):
  magic:            0x12721444 (VM_MAGIC v1)
  instructionCount: number of instructions
  codeOffset:       byte offset to code segment (always 32)
  codeLength:       byte length of code segment
  dataOffset:       byte offset to data segment
  dataLength:       byte length of initialized data (last litLength bytes are raw)
  litLength:        length of string literal section at end of data
  bssLength:        length of zero-initialized memory after data
"""

import struct
import sys
import os
from collections import defaultdict

# QVM v1 opcodes - from q_shared.h / vm_local.h
OPCODES = {
    0x00: ("UNDEF",       0),
    0x01: ("IGNORE",      0),
    0x02: ("BREAK",       0),
    0x03: ("ENTER",       4),  # param = locals size
    0x04: ("LEAVE",       4),  # param = locals size
    0x05: ("CALL",        0),
    0x06: ("PUSH",        0),
    0x07: ("POP",         0),
    0x08: ("CONST",       4),  # param = 32-bit constant
    0x09: ("LOCAL",       4),  # param = offset from frame pointer
    0x0A: ("JUMP",        0),
    
    0x0B: ("EQ",          4),  # param = jump target
    0x0C: ("NE",          4),
    0x0D: ("LTI",         4),
    0x0E: ("LEI",         4),
    0x0F: ("GTI",         4),
    0x10: ("GEI",         4),
    0x11: ("LTU",         4),
    0x12: ("LEU",         4),
    0x13: ("GTU",         4),
    0x14: ("GEU",         4),
    0x15: ("EQF",         4),
    0x16: ("NEF",         4),
    0x17: ("LTF",         4),
    0x18: ("LEF",         4),
    0x19: ("GTF",         4),
    0x1A: ("GEF",         4),
    
    0x1B: ("LOAD1",       0),
    0x1C: ("LOAD2",       0),
    0x1D: ("LOAD4",       0),
    0x1E: ("STORE1",      0),
    0x1F: ("STORE2",      0),
    0x20: ("STORE4",      0),
    0x21: ("ARG",         1),  # param = 1-byte offset
    
    0x22: ("BLOCK_COPY",  4),  # param = size
    
    0x23: ("SEX8",        0),
    0x24: ("SEX16",       0),
    
    0x25: ("NEGI",        0),
    0x26: ("ADD",         0),
    0x27: ("SUB",         0),
    0x28: ("DIVI",        0),
    0x29: ("DIVU",        0),
    0x2A: ("MODI",        0),
    0x2B: ("MODU",        0),
    0x2C: ("MULI",        0),
    0x2D: ("MULU",        0),
    
    0x2E: ("BAND",        0),
    0x2F: ("BOR",         0),
    0x30: ("BXOR",        0),
    0x31: ("BCOM",        0),
    
    0x32: ("LSH",         0),
    0x33: ("RSHI",        0),
    0x34: ("RSHU",        0),
    
    0x35: ("NEGF",        0),
    0x36: ("ADDF",        0),
    0x37: ("SUBF",        0),
    0x38: ("DIVF",        0),
    0x39: ("MULF",        0),
    
    0x3A: ("CVIF",        0),
    0x3B: ("CVFI",        0),
}

# Q3 system calls (trap_*) - negative call addresses
# These are for qagame (server-side game module)
QAGAME_SYSCALLS = {
    -1:  "trap_Print",
    -2:  "trap_Error",
    -3:  "trap_Milliseconds",
    -4:  "trap_Cvar_Register",
    -5:  "trap_Cvar_Update",
    -6:  "trap_Cvar_Set",
    -7:  "trap_Cvar_VariableIntegerValue",
    -8:  "trap_Cvar_VariableStringBuffer",
    -9:  "trap_Argc",
    -10: "trap_Argv",
    -11: "trap_FS_FOpenFile",
    -12: "trap_FS_Read",
    -13: "trap_FS_Write",
    -14: "trap_FS_FCloseFile",
    -15: "trap_SendConsoleCommand",
    -16: "trap_LocateGameData",
    -17: "trap_DropClient",
    -18: "trap_SendServerCommand",
    -19: "trap_SetConfigstring",
    -20: "trap_GetConfigstring",
    -21: "trap_GetUserinfo",
    -22: "trap_SetUserinfo",
    -23: "trap_GetServerinfo",
    -24: "trap_SetBrushModel",
    -25: "trap_Trace",
    -26: "trap_PointContents",
    -27: "trap_InPVS",
    -28: "trap_InPVSIgnorePortals",
    -29: "trap_AdjustAreaPortalState",
    -30: "trap_AreasConnected",
    -31: "trap_LinkEntity",
    -32: "trap_UnlinkEntity",
    -33: "trap_EntitiesInBox",
    -34: "trap_EntityContact",
    -35: "trap_BotAllocateClient",
    -36: "trap_BotFreeClient",
    -37: "trap_GetUsercmd",
    -38: "trap_GetEntityToken",
    -39: "trap_FS_GetFileList",
    -40: "trap_DebugPolygonCreate",
    -41: "trap_DebugPolygonDelete",
    -42: "trap_RealTime",
    -43: "trap_SnapVector",
    -44: "trap_TraceCapsule",
    -45: "trap_EntityContactCapsule",
    -46: "trap_FS_Seek",
    # Bot library calls
    -100: "trap_BotLibSetup",
    -101: "trap_BotLibShutdown",
    -102: "trap_BotLibVarSet",
    -103: "trap_BotLibVarGet",
    -104: "trap_BotLibDefine",
    -105: "trap_BotLibStartFrame",
    -106: "trap_BotLibLoadMap",
    -107: "trap_BotLibUpdateEntity",
    -108: "trap_BotLibTest",
    -109: "trap_BotGetSnapshotEntity",
    -110: "trap_BotGetServerCommand",
    -111: "trap_BotUserCommand",
}

CGAME_SYSCALLS = {
    -1:  "trap_Print",
    -2:  "trap_Error",
    -3:  "trap_Milliseconds",
    -4:  "trap_Cvar_Register",
    -5:  "trap_Cvar_Update",
    -6:  "trap_Cvar_Set",
    -7:  "trap_Cvar_VariableStringBuffer",
    -8:  "trap_Argc",
    -9:  "trap_Argv",
    -10: "trap_Args",
    -11: "trap_FS_FOpenFile",
    -12: "trap_FS_Read",
    -13: "trap_FS_Write",
    -14: "trap_FS_FCloseFile",
    -15: "trap_SendConsoleCommand",
    -16: "trap_AddCommand",
    -17: "trap_SendClientCommand",
    -18: "trap_UpdateScreen",
    -19: "trap_CM_LoadMap",
    -20: "trap_CM_NumInlineModels",
    -21: "trap_CM_InlineModel",
    -22: "trap_CM_LoadModel",
    -23: "trap_CM_TempBoxModel",
    -24: "trap_CM_PointContents",
    -25: "trap_CM_TransformedPointContents",
    -26: "trap_CM_BoxTrace",
    -27: "trap_CM_TransformedBoxTrace",
    -28: "trap_CM_MarkFragments",
    -29: "trap_S_StartSound",
    -30: "trap_S_StartLocalSound",
    -31: "trap_S_ClearLoopingSounds",
    -32: "trap_S_AddLoopingSound",
    -33: "trap_S_AddRealLoopingSound",
    -34: "trap_S_StopLoopingSound",
    -35: "trap_S_UpdateEntityPosition",
    -36: "trap_S_Respatialize",
    -37: "trap_S_RegisterSound",
    -38: "trap_S_StartBackgroundTrack",
    -39: "trap_R_LoadWorldMap",
    -40: "trap_R_RegisterModel",
    -41: "trap_R_RegisterSkin",
    -42: "trap_R_RegisterShader",
    -43: "trap_R_ClearScene",
    -44: "trap_R_AddRefEntityToScene",
    -45: "trap_R_AddPolyToScene",
    -46: "trap_R_AddLightToScene",
    -47: "trap_R_RenderScene",
    -48: "trap_R_SetColor",
    -49: "trap_R_DrawStretchPic",
    -50: "trap_R_ModelBounds",
    -51: "trap_R_LerpTag",
    -52: "trap_GetGlconfig",
    -53: "trap_GetGameState",
    -54: "trap_GetCurrentSnapshotNumber",
    -55: "trap_GetSnapshot",
    -56: "trap_GetServerCommand",
    -57: "trap_GetCurrentCmdNumber",
    -58: "trap_GetUserCmd",
    -59: "trap_SetUserCmdValue",
    -60: "trap_R_RegisterShaderNoMip",
    -61: "trap_MemoryRemaining",
    -62: "trap_R_RegisterFont",
    -63: "trap_Key_IsDown",
    -64: "trap_Key_GetCatcher",
    -65: "trap_Key_SetCatcher",
    -66: "trap_Key_GetKey",
    -67: "trap_PC_AddGlobalDefine",
    -68: "trap_PC_LoadSource",
    -69: "trap_PC_FreeSource",
    -70: "trap_PC_ReadToken",
    -71: "trap_PC_SourceFileAndLine",
    -72: "trap_S_StopBackgroundTrack",
    -73: "trap_RealTime",
    -74: "trap_SnapVector",
    -75: "trap_RemoveCommand",
    -76: "trap_R_LightForPoint",
}


class QVMFile:
    def __init__(self, path, module_type="qagame"):
        self.path = path
        self.module_type = module_type
        
        with open(path, 'rb') as f:
            self.raw = f.read()
        
        self._parse_header()
        self._parse_code()
        self._parse_data()
        self._build_string_table()
        
        if module_type == "qagame":
            self.syscalls = QAGAME_SYSCALLS
        elif module_type == "cgame":
            self.syscalls = CGAME_SYSCALLS
        else:
            self.syscalls = {}
    
    def _parse_header(self):
        h = struct.unpack('<8i', self.raw[:32])
        self.magic = h[0]
        self.instruction_count = h[1]
        self.code_offset = h[2]
        self.code_length = h[3]
        self.data_offset = h[4]
        self.data_length = h[5]
        self.lit_length = h[6]
        self.bss_length = h[7]
        
        assert self.magic == 0x12721444, f"Not a QVM v1 file (magic: 0x{self.magic:08X})"
    
    def _parse_code(self):
        """Parse bytecode into instruction list with byte offsets."""
        code = self.raw[self.code_offset : self.code_offset + self.code_length]
        
        self.instructions = []  # (byte_offset, opcode, param_or_None)
        self.byte_to_insn = {}  # byte_offset -> instruction index
        
        pos = 0
        insn_idx = 0
        while pos < len(code) and insn_idx < self.instruction_count:
            byte_off = pos
            op = code[pos]
            pos += 1
            
            if op in OPCODES:
                name, param_size = OPCODES[op]
            else:
                name, param_size = (f"UNK_{op:02X}", 0)
            
            param = None
            if param_size == 4:
                if pos + 4 <= len(code):
                    param = struct.unpack_from('<i', code, pos)[0]
                    pos += 4
                else:
                    param = 0
            elif param_size == 1:
                if pos < len(code):
                    param = code[pos]
                    pos += 1
                else:
                    param = 0
            
            self.instructions.append((byte_off, op, param))
            self.byte_to_insn[byte_off] = insn_idx
            insn_idx += 1
    
    def _parse_data(self):
        """Parse data segment - byte-swap first part, keep lit section raw."""
        file_data = self.raw[self.data_offset:]
        
        # First part: 32-bit big-endian values that need swapping
        swap_len = len(file_data) - self.lit_length
        if swap_len < 0:
            swap_len = 0
        
        # Build the in-memory data image
        self.data = bytearray()
        
        # Byte-swap the first portion (32-bit values stored big-endian in file)
        for i in range(0, swap_len, 4):
            if i + 4 <= len(file_data):
                val = struct.unpack_from('>I', file_data, i)[0]
                self.data += struct.pack('<I', val)
            else:
                self.data += file_data[i:i+4].ljust(4, b'\x00')
        
        # Append lit section as-is
        if self.lit_length > 0:
            lit_start = len(file_data) - self.lit_length
            self.data += file_data[lit_start:]
        
        self.lit_offset = swap_len  # offset within data segment where lit starts
    
    def _build_string_table(self):
        """Extract string table from data segment."""
        self.strings = {}  # data_address -> string
        
        # Scan entire data segment for null-terminated strings
        data = bytes(self.data)
        i = 0
        while i < len(data):
            if 32 <= data[i] < 127:
                start = i
                while i < len(data) and data[i] != 0 and (32 <= data[i] < 127 or data[i] in (9, 10, 13)):
                    i += 1
                if i < len(data) and data[i] == 0 and (i - start) >= 2:
                    s = data[start:i].decode('ascii', errors='replace')
                    if any(c.isalpha() for c in s):
                        self.strings[start] = s
            i += 1
    
    def get_string(self, addr):
        """Look up a string at the given data segment address."""
        return self.strings.get(addr, None)
    
    def find_functions(self):
        """Find function boundaries using ENTER/LEAVE instructions."""
        functions = []  # (start_insn_idx, locals_size)
        
        for idx, (byte_off, op, param) in enumerate(self.instructions):
            if op == 0x03:  # ENTER
                functions.append((idx, param))
        
        return functions
    
    def find_call_targets(self):
        """Find all CALL targets and CONST values before CALLs (for syscalls)."""
        calls = defaultdict(list)      # target_insn -> [caller_insn, ...]
        syscall_refs = defaultdict(list)  # trap_name -> [caller_insn, ...]
        
        for idx, (byte_off, op, param) in enumerate(self.instructions):
            if op == 0x05:  # CALL
                # The target is on the stack - look at previous instruction
                if idx > 0:
                    prev_off, prev_op, prev_param = self.instructions[idx - 1]
                    if prev_op == 0x08:  # CONST
                        if prev_param < 0:
                            # System call
                            name = self.syscalls.get(prev_param, f"syscall_{-prev_param}")
                            syscall_refs[name].append(idx)
                        else:
                            calls[prev_param].append(idx)
        
        return calls, syscall_refs
    
    def find_string_refs(self):
        """Find CONST instructions that reference string addresses."""
        refs = {}  # insn_idx -> string
        
        for idx, (byte_off, op, param) in enumerate(self.instructions):
            if op == 0x08:  # CONST
                s = self.get_string(param)
                if s is not None:
                    refs[idx] = s
        
        return refs
    
    def disassemble_function(self, start_idx, max_insns=5000):
        """Disassemble a single function starting at ENTER instruction."""
        lines = []
        idx = start_idx
        
        while idx < len(self.instructions) and (idx - start_idx) < max_insns:
            byte_off, op, param = self.instructions[idx]
            
            if op in OPCODES:
                name, _ = OPCODES[op]
            else:
                name = f"UNK_{op:02X}"
            
            comment = ""
            
            # Add string reference comments
            if op == 0x08 and param is not None:
                s = self.get_string(param)
                if s is not None:
                    s_display = s[:60] + "..." if len(s) > 60 else s
                    comment = f'  ; "{s_display}"'
                elif param < 0:
                    sc = self.syscalls.get(param, None)
                    if sc:
                        comment = f"  ; {sc}"
            
            if param is not None:
                if op in (0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
                          0x11, 0x12, 0x13, 0x14, 0x15, 0x16,
                          0x17, 0x18, 0x19, 0x1A):
                    # Branch targets
                    line = f"  {idx:6d}  {name:15s} insn_{param}{comment}"
                elif op == 0x08 and param < 0:
                    line = f"  {idx:6d}  {name:15s} {param}{comment}"
                else:
                    line = f"  {idx:6d}  {name:15s} 0x{param & 0xFFFFFFFF:08X} ({param}){comment}"
            else:
                line = f"  {idx:6d}  {name:15s}{comment}"
            
            lines.append(line)
            
            # Stop at LEAVE (function end) - but only after the first ENTER
            if op == 0x04 and idx > start_idx:  # LEAVE
                break
            
            idx += 1
        
        return lines
    
    def full_disassembly(self):
        """Produce a full annotated disassembly."""
        output = []
        
        # Header info
        output.append(f"; QVM Disassembly: {os.path.basename(self.path)}")
        output.append(f"; Instructions: {self.instruction_count}")
        output.append(f"; Code: {self.code_length} bytes")
        output.append(f"; Data: {self.data_length} bytes (lit: {self.lit_length}, bss: {self.bss_length})")
        output.append(f"; Strings found: {len(self.strings)}")
        output.append("")
        
        # Find functions and call targets
        functions = self.find_functions()
        calls, syscall_refs = self.find_call_targets()
        string_refs = self.find_string_refs()
        
        output.append(f"; Functions found: {len(functions)}")
        output.append(f"; Unique call targets: {len(calls)}")
        output.append(f"; System calls used: {len(syscall_refs)}")
        output.append("")
        
        # System call summary
        output.append("; === SYSTEM CALLS USED ===")
        for name in sorted(syscall_refs.keys()):
            output.append(f";   {name}: {len(syscall_refs[name])} references")
        output.append("")
        
        # Function labels
        func_set = {idx for idx, _ in functions}
        call_target_set = set(calls.keys())
        
        # Build a map of instruction index to known function names
        # Entry points: instruction 0 = vmMain
        func_names = {0: "vmMain"}
        
        # Try to name functions by their first string reference
        for func_idx, locals_size in functions:
            # Look for the first string CONST in this function
            for i in range(func_idx, min(func_idx + 50, len(self.instructions))):
                if i in string_refs:
                    s = string_refs[i]
                    if len(s) < 40 and not s.startswith('^'):
                        func_names.setdefault(func_idx, f"func_{func_idx}  ; near \"{s}\"")
                        break
        
        # Disassemble all instructions
        for idx, (byte_off, op, param) in enumerate(self.instructions):
            # Function header
            if idx in func_set:
                output.append("")
                label = func_names.get(idx, f"func_{idx}")
                callers = calls.get(idx, [])
                if callers:
                    output.append(f"; Called from: {', '.join(f'insn_{c}' for c in callers[:10])}")
                output.append(f"{label}:")
            
            # Branch target label
            if idx in call_target_set and idx not in func_set:
                output.append(f"  target_{idx}:")
            
            if op in OPCODES:
                name, _ = OPCODES[op]
            else:
                name = f"UNK_{op:02X}"
            
            comment = ""
            if op == 0x08 and param is not None:
                s = self.get_string(param)
                if s is not None:
                    s_display = s[:70] + "..." if len(s) > 70 else s
                    comment = f'  ; "{s_display}"'
                elif param < 0:
                    sc = self.syscalls.get(param, None)
                    if sc:
                        comment = f"  ; -> {sc}"
            
            if param is not None:
                if op in (0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
                          0x11, 0x12, 0x13, 0x14, 0x15, 0x16,
                          0x17, 0x18, 0x19, 0x1A):
                    line = f"  {idx:7d}  {name:15s} insn_{param}{comment}"
                elif op == 0x08 and param < 0:
                    line = f"  {idx:7d}  {name:15s} {param}{comment}"
                elif op == 0x21:  # ARG
                    line = f"  {idx:7d}  {name:15s} {param}{comment}"
                else:
                    line = f"  {idx:7d}  {name:15s} 0x{param & 0xFFFFFFFF:08X}{comment}"
            else:
                line = f"  {idx:7d}  {name}{comment}"
            
            output.append(line)
        
        return "\n".join(output)
    
    def summary(self):
        """Print a summary analysis of the QVM."""
        functions = self.find_functions()
        calls, syscall_refs = self.find_call_targets()
        string_refs = self.find_string_refs()
        
        lines = []
        lines.append(f"=== QVM Analysis: {os.path.basename(self.path)} ===")
        lines.append(f"Module type: {self.module_type}")
        lines.append(f"Instructions: {self.instruction_count}")
        lines.append(f"Code: {self.code_length} bytes")
        lines.append(f"Data: {self.data_length} bytes")
        lines.append(f"Lit (strings): {self.lit_length} bytes")
        lines.append(f"BSS: {self.bss_length} bytes")
        lines.append(f"Functions: {len(functions)}")
        lines.append(f"Unique internal calls: {len(calls)}")
        lines.append(f"System calls used: {len(syscall_refs)}")
        lines.append(f"String literals: {len(self.strings)}")
        lines.append("")
        
        lines.append("--- System Calls ---")
        for name in sorted(syscall_refs.keys()):
            lines.append(f"  {name}: {len(syscall_refs[name])} calls")
        lines.append("")
        
        lines.append("--- Largest Functions (by instruction count) ---")
        func_sizes = []
        for i, (start, locals_size) in enumerate(functions):
            # Find end (next LEAVE or next function)
            end = start + 1
            while end < len(self.instructions):
                if self.instructions[end][1] == 0x04:  # LEAVE
                    break
                end += 1
            func_sizes.append((end - start, start, locals_size))
        
        func_sizes.sort(reverse=True)
        for size, start, locals_size in func_sizes[:30]:
            # Find first string ref for name hint
            hint = ""
            for j in range(start, min(start + 30, len(self.instructions))):
                if j in string_refs:
                    hint = f' near "{string_refs[j][:50]}"'
                    break
            lines.append(f"  func_{start}: {size} insns, locals={locals_size}{hint}")
        
        return "\n".join(lines)


def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <qvm_file> [--summary|--disasm|--strings] [--type qagame|cgame|ui]")
        print(f"  --summary   Print analysis summary (default)")
        print(f"  --disasm    Full disassembly output")
        print(f"  --strings   Print all strings")
        print(f"  --type      Module type for syscall naming")
        sys.exit(1)
    
    qvm_path = sys.argv[1]
    mode = "summary"
    module_type = "qagame"
    
    for i, arg in enumerate(sys.argv[2:], 2):
        if arg == "--summary":
            mode = "summary"
        elif arg == "--disasm":
            mode = "disasm"
        elif arg == "--strings":
            mode = "strings"
        elif arg == "--type" and i + 1 < len(sys.argv):
            module_type = sys.argv[i + 1]
    
    qvm = QVMFile(qvm_path, module_type)
    
    if mode == "summary":
        print(qvm.summary())
    elif mode == "disasm":
        print(qvm.full_disassembly())
    elif mode == "strings":
        for addr, s in sorted(qvm.strings.items()):
            print(f"  [0x{addr:06X}] {s}")


if __name__ == "__main__":
    main()
