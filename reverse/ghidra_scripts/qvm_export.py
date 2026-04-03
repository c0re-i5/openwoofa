# Ghidra Headless Export Script
# Exports all labels and comments from a Ghidra program to a text report.
#
# Usage (headless):
#   analyzeHeadless <project> <name> -process <file> \
#     -postScript qvm_export.py <output.txt>
#
# @category QVM
# @author WFA Reverse Engineering Toolkit

from ghidra.program.model.listing import CodeUnit
from ghidra.program.model.symbol import SymbolType

args = getScriptArgs()
if len(args) < 1:
    out_path = "/dev/stdout"
else:
    out_path = args[0]

listing = currentProgram.getListing()
sym_table = currentProgram.getSymbolTable()
mem = currentProgram.getMemory()

outlines = []
outlines.append("=" * 70)
outlines.append("Ghidra Export: " + currentProgram.getName())
outlines.append("=" * 70)
outlines.append("")

# Collect all symbols (labels)
outlines.append("--- LABELS ---")
label_count = 0
for sym in sym_table.getAllSymbols(True):
    name = sym.getName()
    addr = sym.getAddress()
    outlines.append("  0x%08x  %s" % (addr.getOffset(), name))
    label_count += 1
outlines.append("Total labels: %d" % label_count)
outlines.append("")

# Collect all comments
outlines.append("--- COMMENTS ---")
comment_count = 0
block = mem.getMinAddress()
end = mem.getMaxAddress()

cu_iter = listing.getCodeUnits(True)
while cu_iter.hasNext():
    cu = cu_iter.next()
    addr = cu.getAddress()
    
    plate = cu.getComment(CodeUnit.PLATE_COMMENT)
    eol = cu.getComment(CodeUnit.EOL_COMMENT)
    pre = cu.getComment(CodeUnit.PRE_COMMENT)
    post = cu.getComment(CodeUnit.POST_COMMENT)
    
    if plate or eol or pre or post:
        outlines.append("  @ 0x%08x:" % addr.getOffset())
        if plate:
            for line in plate.split("\n"):
                outlines.append("    [PLATE] " + line)
        if eol:
            outlines.append("    [EOL] " + eol)
        if pre:
            outlines.append("    [PRE] " + pre)
        if post:
            outlines.append("    [POST] " + post)
        comment_count += 1

outlines.append("Total annotated addresses: %d" % comment_count)

with open(out_path, "w") as f:
    f.write("\n".join(outlines) + "\n")

print("Exported %d labels and %d annotated addresses to %s" % (label_count, comment_count, out_path))
