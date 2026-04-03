package qvm;

import java.io.*;
import java.nio.*;
import java.util.*;
import java.util.stream.Collectors;

import ghidra.app.util.Option;
import ghidra.app.util.bin.BinaryReader;
import ghidra.app.util.bin.ByteProvider;
import ghidra.app.util.importer.MessageLog;
import ghidra.app.util.opinion.AbstractLibrarySupportLoader;
import ghidra.app.util.opinion.LoadSpec;
import ghidra.framework.model.DomainObject;
import ghidra.program.model.address.*;
import ghidra.program.model.data.*;
import ghidra.program.model.lang.*;
import ghidra.program.model.listing.*;
import ghidra.program.model.mem.*;
import ghidra.program.model.symbol.*;
import ghidra.util.exception.CancelledException;
import ghidra.util.task.TaskMonitor;

/**
 * Ghidra Loader for Quake III Arena QVM v1 bytecode files.
 * 
 * Reads a .qvm file, converts the variable-length instructions to a
 * fixed 8-byte-per-instruction format, and creates memory blocks for
 * code, data, lit, and BSS segments.
 */
public class QVMLoader extends AbstractLibrarySupportLoader {

    private static final int QVM_MAGIC = 0x12721444;
    private static final int INSN_SIZE = 8; // flat binary: 8 bytes per instruction

    // Opcodes with 4-byte parameters
    private static final Set<Integer> PARAM4_OPS = Set.of(
        0x03, 0x04, 0x08, 0x09,
        0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
        0x11, 0x12, 0x13, 0x14,
        0x15, 0x16, 0x17, 0x18, 0x19, 0x1A,
        0x22
    );

    // Opcodes with 1-byte parameter
    private static final Set<Integer> PARAM1_OPS = Set.of(0x21);

    @Override
    public String getName() {
        return "QVM Loader";
    }

    @Override
    public Collection<LoadSpec> findSupportedLoadSpecs(ByteProvider provider) throws IOException {
        List<LoadSpec> loadSpecs = new ArrayList<>();

        if (provider.length() < 32) {
            return loadSpecs;
        }

        BinaryReader reader = new BinaryReader(provider, true); // little-endian
        int magic = reader.readInt(0);

        if (magic == QVM_MAGIC) {
            // Return a LoadSpec matching our QVM processor
            List<LanguageCompilerSpecPair> pairs = new ArrayList<>();
            try {
                LanguageCompilerSpecPair pair = new LanguageCompilerSpecPair(
                    "QVM:LE:32:default", "default");
                pairs.add(pair);
                loadSpecs.add(new LoadSpec(this, 0, pair, true));
            } catch (Exception e) {
                // QVM processor not installed, fall back to raw
            }
        }

        return loadSpecs;
    }

    @Override
    protected void load(ByteProvider provider, LoadSpec loadSpec, List<Option> options,
            Program program, TaskMonitor monitor, MessageLog log)
            throws CancelledException, IOException {

        BinaryReader reader = new BinaryReader(provider, true);
        Memory memory = program.getMemory();
        AddressSpace addrSpace = program.getAddressFactory().getDefaultAddressSpace();

        // Parse QVM header
        int magic = reader.readInt(0);
        int instrCount = reader.readInt(4);
        int codeOffset = reader.readInt(8);
        int codeLength = reader.readInt(12);
        int dataOffset = reader.readInt(16);
        int dataLength = reader.readInt(20);
        int litLength = reader.readInt(24);
        int bssLength = reader.readInt(28);

        log.appendMsg("QVM Header:");
        log.appendMsg("  Instructions: " + instrCount);
        log.appendMsg("  Code: " + codeLength + " bytes");
        log.appendMsg("  Data: " + dataLength + " bytes");
        log.appendMsg("  Lit: " + litLength + " bytes");
        log.appendMsg("  BSS: " + bssLength + " bytes");

        // Parse variable-length instructions into fixed-width format
        byte[] rawCode = provider.readBytes(codeOffset, codeLength);
        byte[] flatCode = new byte[instrCount * INSN_SIZE];
        
        int pos = 0;
        for (int i = 0; i < instrCount && pos < rawCode.length; i++) {
            int op = rawCode[pos] & 0xFF;
            pos++;

            int param = 0;
            if (PARAM4_OPS.contains(op)) {
                if (pos + 4 <= rawCode.length) {
                    param = ByteBuffer.wrap(rawCode, pos, 4)
                            .order(ByteOrder.LITTLE_ENDIAN).getInt();
                    pos += 4;
                }
            } else if (PARAM1_OPS.contains(op)) {
                if (pos < rawCode.length) {
                    param = rawCode[pos] & 0xFF;
                    pos++;
                }
            }

            // Write to flat format: 4-byte opcode + 4-byte param
            int offset = i * INSN_SIZE;
            ByteBuffer.wrap(flatCode, offset, 4)
                    .order(ByteOrder.LITTLE_ENDIAN).putInt(op);
            ByteBuffer.wrap(flatCode, offset + 4, 4)
                    .order(ByteOrder.LITTLE_ENDIAN).putInt(param);
        }

        // Create CODE memory block
        Address codeBase = addrSpace.getAddress(0);
        try {
            MemoryBlock codeBlock = memory.createInitializedBlock(
                "CODE", codeBase, new ByteArrayInputStream(flatCode),
                flatCode.length, monitor, false);
            codeBlock.setRead(true);
            codeBlock.setExecute(true);
            codeBlock.setWrite(false);
        } catch (Exception e) {
            log.appendMsg("Failed to create code block: " + e.getMessage());
            return;
        }

        // Parse data segment
        long fileDataLen = provider.length() - dataOffset;
        byte[] fileData = provider.readBytes(dataOffset, fileDataLen);
        int swapLen = (int) (fileDataLen - litLength);
        if (swapLen < 0) swapLen = 0;

        byte[] memData = new byte[(int) fileDataLen];
        
        // Byte-swap first portion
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
            System.arraycopy(fileData, swapLen, memData, swapLen,
                    Math.min(litLength, fileData.length - swapLen));
        }

        // Create DATA memory block at 0x10000000
        Address dataBase = addrSpace.getAddress(0x10000000L);
        try {
            MemoryBlock dataBlock = memory.createInitializedBlock(
                "DATA", dataBase, new ByteArrayInputStream(memData),
                memData.length, monitor, false);
            dataBlock.setRead(true);
            dataBlock.setWrite(true);
            dataBlock.setExecute(false);
        } catch (Exception e) {
            log.appendMsg("Failed to create data block: " + e.getMessage());
        }

        // Create BSS block
        if (bssLength > 0) {
            Address bssBase = dataBase.add(memData.length);
            try {
                MemoryBlock bssBlock = memory.createUninitializedBlock(
                    "BSS", bssBase, bssLength, false);
                bssBlock.setRead(true);
                bssBlock.setWrite(true);
                bssBlock.setExecute(false);
            } catch (Exception e) {
                log.appendMsg("Failed to create BSS block: " + e.getMessage());
            }
        }

        // Add vmMain entry point label
        SymbolTable symTable = program.getSymbolTable();
        try {
            symTable.createLabel(codeBase, "vmMain", SourceType.IMPORTED);
            program.getFunctionManager().createFunction(
                "vmMain", codeBase, new AddressSet(codeBase), SourceType.IMPORTED);
        } catch (Exception e) {
            log.appendMsg("Failed to create vmMain label: " + e.getMessage());
        }

        // Find and label functions (ENTER instructions)
        monitor.setMessage("Finding functions...");
        int funcCount = 0;
        for (int i = 0; i < instrCount; i++) {
            int offset = i * INSN_SIZE;
            int op = ByteBuffer.wrap(flatCode, offset, 4)
                    .order(ByteOrder.LITTLE_ENDIAN).getInt();
            
            if (op == 0x03) { // ENTER
                Address funcAddr = addrSpace.getAddress(i * INSN_SIZE);
                String funcName = "func_" + i;
                try {
                    symTable.createLabel(funcAddr, funcName, SourceType.ANALYSIS);
                } catch (Exception e) {
                    // ignore duplicate labels
                }
                funcCount++;
            }
        }
        log.appendMsg("Found " + funcCount + " functions");

        // Find string references and add comments
        monitor.setMessage("Adding string references...");
        Map<Integer, String> strings = extractStrings(memData);
        Listing listing = program.getListing();
        int stringRefCount = 0;

        for (int i = 0; i < instrCount; i++) {
            int offset = i * INSN_SIZE;
            int op = ByteBuffer.wrap(flatCode, offset, 4)
                    .order(ByteOrder.LITTLE_ENDIAN).getInt();
            int param = ByteBuffer.wrap(flatCode, offset + 4, 4)
                    .order(ByteOrder.LITTLE_ENDIAN).getInt();

            if (op == 0x08) { // CONST - check for string reference
                String str = strings.get(param);
                if (str != null) {
                    Address addr = addrSpace.getAddress(i * INSN_SIZE);
                    CodeUnit cu = listing.getCodeUnitAt(addr);
                    if (cu != null) {
                        String displayStr = str.length() > 80 ?
                            str.substring(0, 77) + "..." : str;
                        cu.setComment(CodeUnit.EOL_COMMENT,
                            "\"" + displayStr + "\"");
                        stringRefCount++;
                    }
                }
            }
        }
        log.appendMsg("Added " + stringRefCount + " string reference comments");

        // Add string data labels in data segment
        for (Map.Entry<Integer, String> entry : strings.entrySet()) {
            Address strAddr = dataBase.add(entry.getKey());
            String label = "str_" + entry.getKey();
            try {
                symTable.createLabel(strAddr, label, SourceType.ANALYSIS);
            } catch (Exception e) {
                // ignore
            }
        }
    }

    private Map<Integer, String> extractStrings(byte[] data) {
        Map<Integer, String> strings = new TreeMap<>();
        int i = 0;
        while (i < data.length) {
            if (data[i] >= 32 && data[i] < 127) {
                int start = i;
                while (i < data.length && data[i] != 0 &&
                       (data[i] >= 32 && data[i] < 127 ||
                        data[i] == 9 || data[i] == 10)) {
                    i++;
                }
                if (i < data.length && data[i] == 0 && (i - start) >= 3) {
                    String s = new String(data, start, i - start);
                    boolean hasLetter = false;
                    for (char c : s.toCharArray()) {
                        if (Character.isLetter(c)) {
                            hasLetter = true;
                            break;
                        }
                    }
                    if (hasLetter) {
                        strings.put(start, s);
                    }
                }
            }
            i++;
        }
        return strings;
    }

    @Override
    public List<Option> getDefaultOptions(ByteProvider provider, LoadSpec loadSpec,
            DomainObject domainObject, boolean isLoadIntoProgram) {
        List<Option> list = super.getDefaultOptions(provider, loadSpec,
                domainObject, isLoadIntoProgram);
        return list;
    }
}
