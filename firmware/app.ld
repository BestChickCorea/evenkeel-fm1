/* SPDX-License-Identifier: MPL-2.0 */
/* Evenkeel FM1's memory map (after felucca-bsp's examples/hwtest/app.ld, MPL-2.0).
 * Code and constants run in place from XIP (app.bin offset 0 = 0x02000120), the sound data last (.evk_sound:
 * the factory voices and the wave ROM's first part); .data is copied to RAM at start, and .ram_text (code that
 * runs while the flash is busy: the flash driver) into RAMTEXT. One RAM region for everything else (the engine,
 * the effects' delay lines, the internal memory): 432 KiB up to the stacks, which sit above with 256-byte guard
 * bands; NOINIT survives resets. 0x01C7FD50.. is reserved (boot info, mailbox, vector table). */
MEMORY
{
    XIP    (rx)  : ORIGIN = 0x02000120, LENGTH = 0x8DFBC
    RAMTEXT (rwx): ORIGIN = 0x01C00000, LENGTH = 0x6000
    RAM    (rwx) : ORIGIN = 0x01C08000, LENGTH = 0x6C000
    NOINIT (rw)  : ORIGIN = 0x01C7C000, LENGTH = 0x3D50
}
SECTIONS
{
    .text : { KEEP(*(.text.crt0)) *(.text*) *(.rodata*) . = ALIGN(4); _etext = .; } > XIP
    /* (.ram_text: the flash driver, the second core's loop, and the voices' render, EVKP_HOT: the flash is the
       FM-1's slow memory, and this core's audio deadline is on them) */
    .ram_text : { _rt_start = .; KEEP(*(.ram_text*)) . = ALIGN(4); _c1_start = .; KEEP(*(.c1_text*)) . = ALIGN(4); _c1_end = .;
                  _rt_end = .; } > RAMTEXT AT > XIP
    _rt_load = LOADADDR(.ram_text);
    .data : { . = ALIGN(4); _data_start = .; *(.data*) *(.sdata*) . = ALIGN(4); _data_end = .; } > RAM AT > XIP
    _data_load = LOADADDR(.data);
    .evk_sound : { . = ALIGN(4); KEEP(*(.evk_sound)) _sound_end = .; } > XIP
    .bss (NOLOAD) : { _bss_start = .; *(.bss*) *(.sbss*) *(COMMON) . = ALIGN(4); _bss_end = .; } > RAM
    .noinit (NOLOAD) : { *(.noinit*) } > NOINIT
    _guard0 = 0x01C74000; _ustack_lo = 0x01C74100; _ustack_top = 0x01C7A000;
    _guard1 = 0x01C7A000; _sstack_lo = 0x01C7A100; _sstack_top = 0x01C7C000;
    /DISCARD/ : { *(.comment) *(.note*) }
}
