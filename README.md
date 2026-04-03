# OpenWooFA

Open-source recreation of **Weapons Factory Arena (WFA)**, a class-based team mod for Quake III Arena. The game code has been reverse-engineered from the original QVM bytecode and rewritten as native C that loads into the [Quake3e](https://github.com/ec-/Quake3e) engine.

## Status

Work in progress. The core gameplay is functional:

- 9 player classes with unique weapons, abilities, and stats
- CTF and Command Point game types
- HUD, menus, class selection, team management
- Native shared library loading (no QVM)

## Building

Requires GCC on Linux (x86_64). From the repo root:

```bash
cd wfa
make            # builds qagame, cgame, and ui shared libraries
make install    # copies .so files to ~/.q3a/wfa/
```

## Running

You need a Quake III Arena installation and the [Quake3e](https://github.com/ec-/Quake3e) engine. Place the original WFA `pak35.pk3` and `pak35b.pk3` in your `~/.q3a/wfa/` directory, then:

```bash
quake3e.x64 +set fs_game wfa +set g_gametype 4 +set vm_game 0 +set vm_cgame 0 +set vm_ui 0 +set sv_pure 0 +map 2forttron-wfa
```

The `vm_*` cvars must be `0` to load native shared libraries instead of QVMs.

## Directory Structure

```
wfa/                # Game source code
  Makefile
  code/
    game/           # Server-side game logic (qagame)
    cgame/          # Client-side game logic (cgame)
    ui/             # Menu / UI code
reverse/            # Reverse engineering reference
  ghidra_output/    # Ghidra analysis exports
  ghidra_processor/ # Custom Ghidra Q3VM processor
  ghidra_scripts/   # Ghidra analysis scripts
  *.py              # QVM disassembly tools
  *_strings.txt     # Extracted string tables
  *_disasm.txt      # QVM disassembly output
```

## Contributing

Contributions welcome. The `reverse/` directory contains reference material from the original QVM analysis that may be helpful for understanding the original behavior.

## License

The Quake III Arena game source code is licensed under the GPL v2. See the original id Software license terms. WFA-specific additions follow the same license.
