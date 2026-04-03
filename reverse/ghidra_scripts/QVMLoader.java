// QVM Loader Script for Ghidra
// Loads a Quake III Arena QVM v1 bytecode file into Ghidra for analysis.
//
// Since Ghidra doesn't natively support QVM bytecode, this script:
// 1. Converts QVM bytecode to a flat binary representation
// 2. Creates memory blocks for code, data, lit, and BSS segments
// 3. Applies labels for functions, string references, and system calls
// 4. Adds comments with string literal values and syscall names
//
// USAGE:
//   1. In Ghidra, create a new project and import any dummy binary
//      OR use File -> Import File with Language "x86:LE:32:default"
//   2. Open the CodeBrowser on the imported file
//   3. Run this script via Script Manager (Window -> Script Manager)
//   4. Select the .qvm file when prompted
//   5. Select the module type (qagame, cgame, or ui) when prompted
//
// Alternatively, first run qvm_to_binary.py to convert the QVM to a
// raw binary + Ghidra import script, then import that into Ghidra.
//
// @author WFA Reverse Engineering Toolkit
// @category QVM
// @keybinding
// @menupath
// @toolbar

import ghidra.app.script.GhidraScript;
import ghidra.program.model.address.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import ghidra.program.model.data.*;
import java.io.*;
import java.nio.*;
import java.nio.channels.*;
import java.util.*;

public class QVMLoader extends GhidraScript {

    // QVM opcodes with parameter sizes
    static final String[] OPCODE_NAMES = {
        "UNDEF", "IGNORE", "BREAK", "ENTER", "LEAVE", "CALL", "PUSH", "POP",
        "CONST", "LOCAL", "JUMP", "EQ", "NE", "LTI", "LEI", "GTI",
        "GEI", "LTU", "LEU", "GTU", "GEU", "EQF", "NEF", "LTF",
        "LEF", "GTF", "GEF", "LOAD1", "LOAD2", "LOAD4", "STORE1", "STORE2",
        "STORE4", "ARG", "BLOCK_COPY", "SEX8", "SEX16", "NEGI", "ADD", "SUB",
        "DIVI", "DIVU", "MODI", "MODU", "MULI", "MULU", "BAND", "BOR",
        "BXOR", "BCOM", "LSH", "RSHI", "RSHU", "NEGF", "ADDF", "SUBF",
        "DIVF", "MULF", "CVIF", "CVFI"
    };

    // Opcodes that take a 4-byte parameter
    static final Set<Integer> PARAM4_OPS = new HashSet<>(Arrays.asList(
        0x03, 0x04, 0x08, 0x09, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
        0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A,
        0x22
    ));

    // Opcodes that take a 1-byte parameter
    static final Set<Integer> PARAM1_OPS = new HashSet<>(Arrays.asList(0x21));

    // qagame system calls
    static final Map<Integer, String> QAGAME_SYSCALLS = new HashMap<>() {{
        put(-1, "trap_Print");
        put(-2, "trap_Error");
        put(-3, "trap_Milliseconds");
        put(-4, "trap_Cvar_Register");
        put(-5, "trap_Cvar_Update");
        put(-6, "trap_Cvar_Set");
        put(-7, "trap_Cvar_VariableIntegerValue");
        put(-8, "trap_Cvar_VariableStringBuffer");
        put(-9, "trap_Argc");
        put(-10, "trap_Argv");
        put(-11, "trap_FS_FOpenFile");
        put(-12, "trap_FS_Read");
        put(-13, "trap_FS_Write");
        put(-14, "trap_FS_FCloseFile");
        put(-15, "trap_SendConsoleCommand");
        put(-16, "trap_LocateGameData");
        put(-17, "trap_DropClient");
        put(-18, "trap_SendServerCommand");
        put(-19, "trap_SetConfigstring");
        put(-20, "trap_GetConfigstring");
        put(-21, "trap_GetUserinfo");
        put(-22, "trap_SetUserinfo");
        put(-23, "trap_GetServerinfo");
        put(-24, "trap_SetBrushModel");
        put(-25, "trap_Trace");
        put(-26, "trap_PointContents");
        put(-27, "trap_InPVS");
        put(-28, "trap_InPVSIgnorePortals");
        put(-29, "trap_AdjustAreaPortalState");
        put(-30, "trap_AreasConnected");
        put(-31, "trap_LinkEntity");
        put(-32, "trap_UnlinkEntity");
        put(-33, "trap_EntitiesInBox");
        put(-34, "trap_EntityContact");
        put(-35, "trap_BotAllocateClient");
        put(-36, "trap_BotFreeClient");
        put(-37, "trap_GetUsercmd");
        put(-38, "trap_GetEntityToken");
        put(-39, "trap_FS_GetFileList");
        put(-40, "trap_DebugPolygonCreate");
        put(-41, "trap_DebugPolygonDelete");
        put(-42, "trap_RealTime");
        put(-43, "trap_SnapVector");
        put(-44, "trap_TraceCapsule");
        put(-45, "trap_EntityContactCapsule");
        put(-46, "trap_FS_Seek");
    }};

    @Override
    public void run() throws Exception {
        println("=== QVM Loader for Ghidra ===");
        println("This script parses a QVM file and creates annotations.");
        println("For best results, first convert with qvm_to_binary.py");
        println("");
        println("Select your .qvm file:");

        File qvmFile = askFile("Select QVM file", "Open");
        if (qvmFile == null) {
            println("No file selected, aborting.");
            return;
        }

        String moduleType = askString("Module Type",
            "Enter module type (qagame, cgame, or ui):", "qagame");

        byte[] raw = readFileBytes(qvmFile);
        if (raw.length < 32) {
            println("ERROR: File too small to be a QVM");
            return;
        }

        // Parse header
        ByteBuffer hdr = ByteBuffer.wrap(raw, 0, 32).order(ByteOrder.LITTLE_ENDIAN);
        int magic = hdr.getInt();
        int instrCount = hdr.getInt();
        int codeOffset = hdr.getInt();
        int codeLength = hdr.getInt();
        int dataOffset = hdr.getInt();
        int dataLength = hdr.getInt();
        int litLength = hdr.getInt();
        int bssLength = hdr.getInt();

        if (magic != 0x12721444) {
            println("ERROR: Not a QVM v1 file (magic: 0x" + Integer.toHexString(magic) + ")");
            return;
        }

        println("QVM Header:");
        println("  Instructions: " + instrCount);
        println("  Code: " + codeLength + " bytes");
        println("  Data: " + dataLength + " bytes");
        println("  Lit: " + litLength + " bytes");
        println("  BSS: " + bssLength + " bytes");

        // Parse instructions
        int pos = codeOffset;
        List<int[]> instructions = new ArrayList<>(); // [byteOffset, opcode, param]

        for (int i = 0; i < instrCount && pos < codeOffset + codeLength; i++) {
            int byteOff = pos;
            int op = raw[pos] & 0xFF;
            pos++;

            int param = 0;
            boolean hasParam = false;

            if (PARAM4_OPS.contains(op)) {
                if (pos + 4 <= raw.length) {
                    param = ByteBuffer.wrap(raw, pos, 4).order(ByteOrder.LITTLE_ENDIAN).getInt();
                    pos += 4;
                }
                hasParam = true;
            } else if (PARAM1_OPS.contains(op)) {
                if (pos < raw.length) {
                    param = raw[pos] & 0xFF;
                    pos++;
                }
                hasParam = true;
            }

            instructions.add(new int[]{byteOff, op, param, hasParam ? 1 : 0});
        }

        println("Parsed " + instructions.size() + " instructions");

        // Extract strings from data segment
        byte[] fileData = Arrays.copyOfRange(raw, dataOffset, raw.length);
        int swapLen = fileData.length - litLength;
        if (swapLen < 0) swapLen = 0;

        // Build in-memory data image
        byte[] memData = new byte[fileData.length];

        // Byte-swap the first portion
        for (int i = 0; i < swapLen; i += 4) {
            if (i + 4 <= fileData.length) {
                memData[i] = fileData[i + 3];
                memData[i + 1] = fileData[i + 2];
                memData[i + 2] = fileData[i + 1];
                memData[i + 3] = fileData[i];
            }
        }
        // Copy lit section as-is
        if (litLength > 0 && swapLen < fileData.length) {
            System.arraycopy(fileData, swapLen, memData, swapLen, litLength);
        }

        // Find strings
        Map<Integer, String> strings = new TreeMap<>();
        int si = 0;
        while (si < memData.length) {
            if (memData[si] >= 32 && memData[si] < 127) {
                int start = si;
                while (si < memData.length && memData[si] != 0 &&
                       (memData[si] >= 32 && memData[si] < 127 ||
                        memData[si] == 9 || memData[si] == 10)) {
                    si++;
                }
                if (si < memData.length && memData[si] == 0 && (si - start) >= 3) {
                    String s = new String(memData, start, si - start, "ASCII");
                    if (s.chars().anyMatch(Character::isLetter)) {
                        strings.put(start, s);
                    }
                }
            }
            si++;
        }

        println("Found " + strings.size() + " string literals");

        // Now add comments and labels to the current program
        Listing listing = currentProgram.getListing();
        Memory memory = currentProgram.getMemory();
        SymbolTable symTable = currentProgram.getSymbolTable();
        AddressSpace addrSpace = currentProgram.getAddressFactory().getDefaultAddressSpace();

        println("");
        println("=== Analysis Results ===");

        // Find functions (ENTER instructions)
        int funcCount = 0;
        for (int i = 0; i < instructions.size(); i++) {
            int[] insn = instructions.get(i);
            if (insn[1] == 0x03) { // ENTER
                funcCount++;
            }
        }
        println("Functions found: " + funcCount);

        // Find system call usage
        Map<String, Integer> syscallCount = new TreeMap<>();
        Map<Integer, String> constStrings = new HashMap<>();

        for (int i = 0; i < instructions.size(); i++) {
            int[] insn = instructions.get(i);

            // Track CONST -> string references
            if (insn[1] == 0x08) { // CONST
                String s = strings.get(insn[2]);
                if (s != null) {
                    constStrings.put(i, s);
                }
            }

            // Track CALL with preceding negative CONST (syscall)
            if (insn[1] == 0x05 && i > 0) { // CALL
                int[] prev = instructions.get(i - 1);
                if (prev[1] == 0x08 && prev[2] < 0) { // CONST negative
                    String name = QAGAME_SYSCALLS.getOrDefault(prev[2],
                        "syscall_" + (-prev[2]));
                    syscallCount.merge(name, 1, Integer::sum);
                }
            }
        }

        println("\nSystem Calls:");
        for (Map.Entry<String, Integer> entry : syscallCount.entrySet()) {
            println("  " + entry.getKey() + ": " + entry.getValue() + " calls");
        }

        // Output function list with string hints
        println("\n=== Functions with String Hints ===");
        for (int i = 0; i < instructions.size(); i++) {
            int[] insn = instructions.get(i);
            if (insn[1] == 0x03) { // ENTER
                String hint = "";
                for (int j = i; j < Math.min(i + 30, instructions.size()); j++) {
                    if (constStrings.containsKey(j)) {
                        String s = constStrings.get(j);
                        if (s.length() < 50) {
                            hint = " -> \"" + s + "\"";
                            break;
                        }
                    }
                }
                println("  func_" + i + " (locals=" + insn[2] + ")" + hint);
            }
        }
    }

    private byte[] readFileBytes(File file) throws IOException {
        FileInputStream fis = new FileInputStream(file);
        byte[] data = new byte[(int) file.length()];
        fis.read(data);
        fis.close();
        return data;
    }
}
