# Ghidra Headless Annotation Script for QVM flat binaries
# Loads annotation data from a JSON symbols file.
#
# Usage (headless):
#   analyzeHeadless <project> <name> -import file.bin ... \
#     -postScript qvm_annotate_headless.py <symbols.json>
#
# The symbols JSON path is passed as a script argument.
#
# @category QVM
# @author WFA Reverse Engineering Toolkit

import json
import os

from ghidra.program.model.symbol import SourceType
from ghidra.program.model.listing import CodeUnit
from ghidra.app.cmd.label import AddLabelCmd


def get_addr(insn_idx):
    return currentProgram.getAddressFactory().getDefaultAddressSpace().getAddress(insn_idx * 8)


def set_label(addr, name):
    cmd = AddLabelCmd(addr, name, SourceType.USER_DEFINED)
    cmd.applyTo(currentProgram)


def set_comment(addr, text, comment_type=CodeUnit.EOL_COMMENT):
    listing = currentProgram.getListing()
    cu = listing.getCodeUnitAt(addr)
    if cu is not None:
        cu.setComment(comment_type, text)


# Get symbols file path from script arguments
args = getScriptArgs()
if len(args) < 1:
    print("ERROR: Provide symbols JSON path as script argument")
    print("Usage: -postScript qvm_annotate_headless.py /path/to/symbols.json")
else:
    sym_path = args[0]
    print("Loading symbols from: " + sym_path)

    with open(sym_path, "r") as f:
        data = json.load(f)

    module_type = data.get("module_type", "unknown")
    print("Module type: " + module_type)

    # --- Apply function labels ---
    functions = data.get("functions", [])
    print("Applying %d function labels..." % len(functions))

    for func in functions:
        start = func["start"]
        addr = get_addr(start)
        name = "func_%d" % start
        set_label(addr, name)

        hints = func.get("string_hints", [])
        locals_size = func.get("locals", 0)
        size = func.get("size", 0)
        plate = "Size: %d insns | Locals: %d bytes" % (size, locals_size)
        if hints:
            plate += "\nFirst string: " + hints[0]
        set_comment(addr, plate, CodeUnit.PLATE_COMMENT)

    print("Applied %d function labels" % len(functions))

    # --- Apply string reference comments ---
    strings = data.get("strings", {})
    print("Applying %d string references..." % len(strings))

    count = 0
    for insn_idx_str, text in strings.items():
        insn_idx = int(insn_idx_str)
        addr = get_addr(insn_idx)
        display = text[:80]
        set_comment(addr, '"' + display + '"')
        count += 1

    print("Applied %d string references" % count)

    # --- Apply syscall comments ---
    syscall_refs = data.get("syscall_refs", {})
    total = 0
    print("Applying syscall annotations...")

    for name, callers in syscall_refs.items():
        for caller_idx in callers:
            addr = get_addr(caller_idx)
            set_comment(addr, "CALL " + name)
            total += 1

    print("Applied %d syscall annotations" % total)

    # --- vmMain entry point ---
    set_label(get_addr(0), "vmMain")

    if module_type == "qagame":
        vmMain_comment = ("vmMain - VM entry point\n"
            "  case 0: GAME_INIT\n  case 1: GAME_SHUTDOWN\n"
            "  case 2: GAME_CLIENT_CONNECT\n  case 3: GAME_CLIENT_BEGIN\n"
            "  case 4: GAME_CLIENT_USERINFO_CHANGED\n  case 5: GAME_CLIENT_DISCONNECT\n"
            "  case 6: GAME_CLIENT_COMMAND\n  case 7: GAME_CLIENT_THINK\n"
            "  case 8: GAME_RUN_FRAME\n  case 9: GAME_CONSOLE_COMMAND")
    elif module_type == "cgame":
        vmMain_comment = ("vmMain - VM entry point\n"
            "  case 0: CG_INIT\n  case 1: CG_SHUTDOWN\n"
            "  case 2: CG_CONSOLE_COMMAND\n  case 3: CG_DRAW_ACTIVE_FRAME\n"
            "  case 4: CG_CROSSHAIR_PLAYER\n  case 5: CG_LAST_ATTACKER\n"
            "  case 6: CG_KEY_EVENT\n  case 7: CG_MOUSE_EVENT\n"
            "  case 8: CG_EVENT_HANDLING")
    elif module_type == "ui":
        vmMain_comment = ("vmMain - VM entry point\n"
            "  case 0: UI_GETAPIVERSION\n  case 1: UI_INIT\n"
            "  case 2: UI_SHUTDOWN\n  case 3: UI_KEY_EVENT\n"
            "  case 4: UI_MOUSE_EVENT\n  case 5: UI_REFRESH\n"
            "  case 6: UI_IS_FULLSCREEN\n  case 7: UI_SET_ACTIVE_MENU\n"
            "  case 8: UI_CONSOLE_COMMAND\n  case 9: UI_DRAW_CONNECT_SCREEN")
    else:
        vmMain_comment = "vmMain - VM entry point"

    set_comment(get_addr(0), vmMain_comment, CodeUnit.PLATE_COMMENT)
    print("=== Annotation complete ===")
