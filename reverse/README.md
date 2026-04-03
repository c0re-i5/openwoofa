# WFA QVM Reverse Engineering Toolkit

Tools for analyzing the compiled WFA (Weapons Factory Arena) v3.5b QVM bytecode
files using Ghidra and standalone Python scripts.

## Overview

WFA's game logic is compiled into Q3 Virtual Machine (QVM) bytecode. Since no
source code is available, these tools help reverse-engineer the bytecode to
understand the game mechanics for reimplementation.

### QVM Files Analyzed

| Module | File | Instructions | Functions | Strings |
|--------|------|-------------|-----------|---------|
| qagame (server) | `pak35b_vm/vm/qagame.qvm` | 231,751 | 1,181 | 2,740 |
| cgame (client) | `pak35b_vm/vm/cgame.qvm` | 216,486 | ~1,000 | 2,914 |
| ui (interface) | `pak35_vm/vm/ui.qvm` | 91,618 | ~500 | 1,728 |

## Tool Summary

### 1. `qvm_disasm.py` - Standalone QVM Disassembler

Full disassembler that produces annotated text output with string cross-refs
and syscall naming.

```bash
# Summary
python3 qvm_disasm.py pak35b_vm/vm/qagame.qvm --type qagame --summary

# Full disassembly
python3 qvm_disasm.py pak35b_vm/vm/qagame.qvm --type qagame --disasm > qagame_disasm.txt

# Extract strings only
python3 qvm_disasm.py pak35b_vm/vm/qagame.qvm --strings
```

### 2. `qvm_to_binary.py` - QVM-to-Flat-Binary Converter

Converts QVM files to a Ghidra-importable flat binary format where each
instruction is exactly 8 bytes (4-byte opcode + 4-byte parameter), making
addresses predictable.

```bash
python3 qvm_to_binary.py pak35b_vm/vm/qagame.qvm --type qagame --output-dir ghidra_output
```

**Generates:**
- `qagame_flat.bin` - Flat code binary (instruction N at offset N*8)
- `qagame_data.bin` - Data segment binary (strings and initialized data)
- `qagame_ghidra_annotate.py` - Ghidra Jython script for labels/comments
- `qagame_symbols.json` - JSON symbol database with function info, xrefs, strings

### 3. `ghidra_processor/` - Ghidra QVM Processor Module

Complete Ghidra processor module including:
- **SLEIGH specification** (`QVM.slaspec`) - Defines all 60 QVM opcodes with
  proper p-code semantics for decompilation
- **Processor spec** (`QVM.pspec`) - Defines registers (TOS, NOS, SP, FP, etc.)
- **Compiler spec** (`QVM.cspec`) - Stack-based calling convention
- **Loader** (`QVMLoader.java`) - Parses .qvm files, creates memory blocks,
  applies labels and string cross-references

### 4. `ghidra_scripts/QVMLoader.java` - Standalone Ghidra Script

Alternative Java GhidraScript that can be run from the Script Manager on any
file to analyze a QVM. Choose a .qvm file and module type when prompted.

## Ghidra Import Guide

### Method A: Using the QVM Processor Module (Recommended)

1. Copy `ghidra_processor/` to Ghidra's `Extensions/` directory
2. Restart Ghidra and enable the extension
3. File → Import File → select `.qvm` file
4. The QVM Loader will auto-detect and import it
5. Open in CodeBrowser → Ghidra will disassemble using SLEIGH spec

### Method B: Using Flat Binary + Annotation Script

1. Run the converter:
   ```bash
   python3 qvm_to_binary.py pak35b_vm/vm/qagame.qvm --type qagame --output-dir ghidra_output
   ```
2. In Ghidra: File → Import File → select `qagame_flat.bin`
3. Format: **Raw Binary**
4. Language: `DATA:LE:32:default` (or install QVM processor first)
5. Open in CodeBrowser
6. Window → Script Manager → Run `qagame_ghidra_annotate.py`

### Method C: Using the GhidraScript

1. Copy `ghidra_scripts/QVMLoader.java` to your Ghidra scripts directory
2. Open any program in CodeBrowser
3. Window → Script Manager → find QVMLoader → Run
4. Select the `.qvm` file and module type

## Key Findings

### Function Identification

From qagame.qvm analysis:

**Most-called functions (utilities):**
- `func_158162` (296 calls) - PrintMsg / string formatter
- `func_30983` (262 calls) - likely `strlen` or similar
- `func_31325` (216 calls) - `Com_sprintf`
- `func_72590` (169 calls) - likely entity accessor
- `func_48182` (80 calls) - `ClientName`

**Largest functions (core game logic):**
- `func_123427` (2,668 insns) - large game logic handler
- `func_98980` (2,482 insns) - major game logic
- `func_158986` (2,337 insns) - major game logic
- `func_84464` (2,227 insns) - `game_enter` / player spawn
- `func_227110` (1,484 insns) - vote handling
- `func_213143` (1,096 insns) - disguise system

**WFA-specific functions identified by string refs:**
- `func_213143` - disguise system ("Only assassins can disguise themselves")
- `func_120910` - kamikaze timer
- `func_139580` - sentry killer
- `func_168581` - noclass handling
- `func_175918` - grapple reset
- `func_84464` - game_enter / player initialization

### Custom Weapons & Items

Entities found in strings: `weapon_freezegun`, `weapon_flamethrower`,
`weapon_megachaingun`, `weapon_sniperrifle`, `weapon_dartlauncher`,
`weapon_uzi`, `weapon_napalmlauncher`, `weapon_sentrykiller`,
`weapon_hyperblaster`, `weapon_pistol`, `weapon_flachettegun`,
`weapon_singleshotgun`, `weapon_knife`, `weapon_pipebombgrenade`,
`weapon_napalmgrenade`, `weapon_plaguegrenade`, `weapon_flashgrenade`,
`weapon_handgrenade`, `weapon_turretgrenade`, `weapon_shrapnelgrenade`,
`weapon_goodyeargrenade`, `weapon_magnotrongrenade`,
`weapon_proximitygrenade`, `weapon_empgrenade`

### Death Types (MOD_*)

`MOD_DART_LAUNCHER`, `MOD_NAPALMGRENADE`, `MOD_PLAGUEGRENADE`,
`MOD_PIPEBOMB`, `MOD_GRAPPLE`, `MOD_EMPGRENADE`, `MOD_SENTRY_ROCKET`,
`MOD_SENTRY`, `MOD_PLAGUE`, `MOD_PLASMABOMB`, `MOD_FROZEN`,
`MOD_FREEZEGUN`, `MOD_NURSEHEAL`, `MOD_NAPALM_ROCKET`,
`MOD_SENTRYKILLER`, `MOD_KAMIKAZE`, `MOD_FLAMETHROWER`,
`MOD_FLACHETTEGUN`, `MOD_IONFUSER`, `MOD_SNIPERRIFLE`,
`MOD_MEGACHAIN`, `MOD_HEADSHOT`, `MOD_LEGSHOT`

## QVM Architecture Reference

```
QVM v1 Format:
  Header: 32 bytes (8 x int32)
    magic=0x12721444, instrCount, codeOffset, codeLength,
    dataOffset, dataLength, litLength, bssLength
  
  Code segment: variable-length bytecode
    Opcodes: 1 byte each
    Parameters: 0, 1, or 4 bytes depending on opcode
    
  Data segment:
    First (dataLength - litLength) bytes: 32-bit values (big-endian in file)
    Last litLength bytes: raw string literals (ASCII)
    
  BSS: zero-filled memory (size = bssLength)

Stack machine with:
  - Data stack (SP): function locals and call frames
  - Operand stack (OPSTACK): expression evaluation
  - 60 opcodes for arithmetic, memory, control flow
  - System calls via CALL with negative addresses (trap_* functions)
```

## File Layout

```
reverse/
├── README.md                          # This file
├── qvm_disasm.py                      # Standalone QVM disassembler
├── qvm_to_binary.py                   # QVM -> flat binary converter
├── qagame_disasm.txt                  # Full qagame disassembly (235K lines)
├── qagame_strings.txt                 # Extracted strings
├── pak35b_vm/vm/                      # Extracted QVM files
│   ├── qagame.qvm
│   └── cgame.qvm
├── pak35_vm/vm/
│   ├── qagame.qvm
│   ├── cgame.qvm
│   └── ui.qvm
├── ghidra_output/                     # Generated Ghidra import files
│   ├── qagame_flat.bin                # Flat code binary
│   ├── qagame_data.bin                # Data segment binary
│   ├── qagame_ghidra_annotate.py      # Ghidra annotation script
│   ├── qagame_symbols.json            # Symbol database
│   ├── cgame_flat.bin
│   ├── cgame_data.bin
│   ├── cgame_ghidra_annotate.py
│   ├── cgame_symbols.json
│   ├── ui_flat.bin
│   ├── ui_data.bin
│   ├── ui_ghidra_annotate.py
│   └── ui_symbols.json
├── ghidra_scripts/
│   └── QVMLoader.java                 # Ghidra standalone analysis script
└── ghidra_processor/                  # Ghidra processor module
    ├── Module.manifest
    ├── extension.properties
    ├── data/languages/
    │   ├── QVM.slaspec                # SLEIGH instruction definitions
    │   ├── QVM.pspec                  # Processor specification
    │   ├── QVM.cspec                  # Compiler specification
    │   ├── QVM.ldefs                  # Language definitions
    │   └── QVM.opinion                # File format opinions
    └── src/main/java/qvm/
        └── QVMLoader.java             # Ghidra file loader plugin
```
