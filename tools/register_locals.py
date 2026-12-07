#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Keep the guest CPU's registers in each lifted function's locals.

The lifter writes the guest registers (eax..edi, esp, xmm0..7, mm0..7) as fields of the global
recomp_runtime. Guest memory is reached through pointers, and the program is built without strict
aliasing, so the compiler must assume any guest store may change any register: after every store it
reads them back from memory, and it can keep none of them in a host register. That bookkeeping, not
the game's own work, is most of what the game thread does (issue: Steam Deck speed).

This rewrites a copy of each generated chunk so every function works on locals instead:
  - at entry, the registers the function names are copied in from recomp_runtime;
  - before every call out (a direct call, RECOMP_ABI_CALL, an indirect call or tail, the debug
    service, an unimplemented instruction, a breakpoint) and before every return, they are copied
    back; after a call returns they are copied in again.
Calls are the only places other code can see or change the registers: all guest code runs on one
host thread, the generated code never takes a register's address and never longjmps. The guest's
EBP, flags, FPU stack and direction flag stay where they are.

Usage: register_locals.py SOURCE_DIR OUT_DIR  (the chunks recomp_NNNN.c; other files are copied)
"""
import re
import sys
from pathlib import Path

GPRS = ["eax", "ecx", "edx", "ebx", "esi", "edi", "esp"]
# (each register's home, through a pointer taken before the names below are redefined: the names are
# also recomp_runtime's field names)
REGISTERS = ([(name, "(*rl_home_%s)" % name, "uint32_t") for name in GPRS] +
             [("xmm%d" % i, "rl_home_xmm[%d]" % i, "RecompXmm") for i in range(8)] +
             [("mm%d" % i, "rl_home_mmx[%d]" % i, "RecompMmx") for i in range(8)])
HOMES = "".join("static uint32_t *const rl_home_%s = &recomp_runtime.registers.%s;\n" % (n, n) for n in GPRS) + \
    "static RecompXmm *const rl_home_xmm = recomp_runtime.xmm;\n" \
    "static RecompMmx *const rl_home_mmx = recomp_runtime.mmx;\n"

# After the chunk's includes: the register names become locals, the calls out spill and reload.
PRELUDE = """
/* ---- register_locals.py: guest registers in locals (see tools/register_locals.py) ---- */
%(undefs)s
%(homes)s
%(defines)s
#define g_esp esp
#undef RECOMP_ABI_CALL
#define RECOMP_ABI_CALL(va, fn) do { \\
    RecompFunction manual = recomp_lookup_manual((uint32_t)(va)); \\
    RL_SPILL(); \\
    if (manual != NULL) manual(); \\
    else (fn)(); \\
    RL_LOAD(); \\
} while (0)
#undef RECOMP_ICALL_SAFE
#define RECOMP_ICALL_SAFE(address, saved_esp) do { \\
    uint32_t rl_address = (uint32_t)(address), rl_saved_esp = (uint32_t)(saved_esp); \\
    RL_SPILL(); \\
    recomp_dispatch_indirect_site(rl_address, rl_saved_esp, __FILE__, __LINE__); \\
    RL_LOAD(); \\
} while (0)
#undef RECOMP_ICALL_SAFE_AT
#define RECOMP_ICALL_SAFE_AT(address, saved_esp, site) RECOMP_ICALL_SAFE(address, saved_esp)
#undef RECOMP_ITAIL
#define RECOMP_ITAIL(address) do { \\
    uint32_t rl_address = (uint32_t)(address); \\
    RL_SPILL(); \\
    recomp_dispatch_indirect_site(rl_address, *rl_home_esp, __FILE__, __LINE__); \\
    RL_LOAD(); \\
} while (0)
#undef RECOMP_UNIMPL
#define RECOMP_UNIMPL(text, va) do { RL_SPILL(); recomp_unimpl((text), (va)); RL_LOAD(); } while (0)
#undef __debugbreak
#define __debugbreak() do { RL_SPILL(); recomp_generated_breakpoint(__FILE__, __LINE__); RL_LOAD(); } while (0)
/* Guest memory through the function's own copy of the RAM base (rl_ram, reloaded with the registers after a
   call: the runtime clears it while a watch is armed), so a store can't make the compiler read it again. */
static inline __attribute__((always_inline)) uint8_t *rl_ram_span(uint8_t *ram, uint32_t address, size_t width)
{
    const uint32_t window = address & ~(RECOMP_XBOX_RAM_SIZE - 1u);
    const uint32_t offset = address & (RECOMP_XBOX_RAM_SIZE - 1u);
    if (ram != NULL && width <= RECOMP_XBOX_RAM_SIZE - offset &&
        (window == 0u || window == RECOMP_XBOX_CACHED_ALIAS || window == RECOMP_XBOX_PHYSICAL_ALIAS))
        return ram + offset;
    return NULL;
}
static inline __attribute__((always_inline)) uint8_t *rl_memory(uint8_t *ram, uint32_t address, size_t width)
{
    uint8_t *memory = rl_ram_span(ram, address, width);
    return memory != NULL ? memory : recomp_memory(address, width);
}
#undef MEM32
#undef MEM16
#undef MEM8
#undef SMEM32
#undef SMEM64
#undef SMEM16
#undef SMEM8
#undef MEMF
#undef MEMD
#define MEM32(address) (*(uint32_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 4u))
#define MEM16(address) (*(uint16_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 2u))
#define MEM8(address) (*(uint8_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 1u))
#define SMEM32(address) (*(int32_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 4u))
#define SMEM64(address) (*(int64_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 8u))
#define SMEM16(address) (*(int16_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 2u))
#define SMEM8(address) (*(int8_t *)(void *)rl_memory(rl_ram, (uint32_t)(address), 1u))
/* (the packed SSE and MMX transfers the same way: plain RAM copied inline, anything else as before) */
static inline __attribute__((always_inline)) void rl_load(uint8_t *ram, void *to, uint32_t from, size_t size)
{
    const uint8_t *memory = rl_ram_span(ram, from, size);
    if (memory != NULL) __builtin_memcpy(to, memory, size);
    else recomp_guest_load(to, from, size);
}
static inline __attribute__((always_inline)) void rl_store(uint8_t *ram, uint32_t to, const void *from, size_t size)
{
    uint8_t *memory = rl_ram_span(ram, to, size);
    if (memory != NULL) __builtin_memcpy(memory, from, size);
    else recomp_guest_store(to, from, size);
}
static inline __attribute__((always_inline)) RecompXmm rl_xmm_mem(uint8_t *ram, uint32_t address)
{
    RecompXmm value;
    rl_load(ram, &value, address, 16u);
    return value;
}
static inline __attribute__((always_inline)) RecompMmx rl_mmx_mem(uint8_t *ram, uint32_t address)
{
    RecompMmx value;
    rl_load(ram, &value, address, 8u);
    return value;
}
#undef XMM_MEM
#undef XMM_STORE
#undef XMM_LOAD_LOW
#undef XMM_STORE_LOW
#undef XMM_LOAD_HIGH
#undef XMM_STORE_HIGH
#undef MMX_STORE
#define XMM_MEM(address) rl_xmm_mem(rl_ram, (uint32_t)(address))
#define XMM_STORE(address, reg) rl_store(rl_ram, (uint32_t)(address), &(reg), 16u)
#define XMM_LOAD_LOW(reg, address) rl_load(rl_ram, &(reg).f[0], (uint32_t)(address), 8u)
#define XMM_STORE_LOW(address, reg) rl_store(rl_ram, (uint32_t)(address), &(reg).f[0], 8u)
#define XMM_LOAD_HIGH(reg, address) rl_load(rl_ram, &(reg).f[2], (uint32_t)(address), 8u)
#define XMM_STORE_HIGH(address, reg) rl_store(rl_ram, (uint32_t)(address), &(reg).f[2], 8u)
#define MMX_MEM(address) rl_mmx_mem(rl_ram, (uint32_t)(address))
#define MMX_STORE(address, reg) rl_store(rl_ram, (uint32_t)(address), &(reg).q, 8u)
#define MEMF(address) (*(float *)(void *)rl_memory(rl_ram, (uint32_t)(address), 4u))
#define MEMD(address) (*(double *)(void *)rl_memory(rl_ram, (uint32_t)(address), 8u))
#define RL_CALL(call) do { RL_SPILL(); call; RL_LOAD(); } while (0)
#define RL_RETURN() do { RL_SPILL(); return; } while (0)
/* rep stosd: the lifter's loop stores each word through a checked access (and, as a store may alias anything,
   reloads the RAM base every time); a forward fill wholly in plain RAM is one checked span instead. */
#define RL_REP_STOSD() do { \
    uint8_t *rl_to = !g_df && ecx != 0u ? rl_ram_span(rl_ram, edi, (size_t)ecx * 4u) : NULL; \
    if (rl_to != NULL) { \
        const uint32_t rl_value = eax; \
        for (uint32_t rl_i = 0; rl_i < ecx; ++rl_i) __builtin_memcpy(rl_to + rl_i * 4u, &rl_value, 4u); \
        edi += ecx * 4u; \
    } else { \
        uint32_t _i; int32_t _st = RECOMP_DF_STEP(4); \
        for (_i = 0; _i < ecx; _i++) MEM32(edi + _i*_st) = eax; \
        edi += ecx * _st; \
    } \
} while (0)
/* ---- end register_locals.py ---- */
"""

FUNCTION = re.compile(r"^void ((?:sub_[0-9A-Fa-f]+)|xbe_entry_point)\(void\)\n\{\n", re.M)
WORD = re.compile(r"\b(%s)\b" % "|".join(name for name, _, _ in REGISTERS))
DIRECT_CALL = re.compile(r"(?<![\w.])(sub_[0-9A-Fa-f]+\(\)|recomp_debug_service\([^;]*?\));")
RETURN = re.compile(r"\breturn;")
REP_STOSD = "{ uint32_t _i; int32_t _st = RECOMP_DF_STEP(4); for (_i = 0; _i < ecx; _i++) MEM32(edi + _i*_st) = eax; edi += ecx * _st; }"


def prelude():
    undefs = "\n".join("#undef %s" % name for name, _, _ in REGISTERS) + "\n#undef g_esp"
    # (the names are #defined to the locals; a function that names none never reads them)
    defines = "\n".join("#define %s rl_%s" % (name, name) for name, _, _ in REGISTERS)
    return PRELUDE % dict(undefs=undefs, homes=HOMES, defines=defines)


def body_end(text, start):
    """The index of the closing brace of the function whose body starts at text[start]."""
    end = text.find("\n}\n", start)
    if end < 0:
        sys.exit("register_locals: a function with no end")
    return end + 1


def rewrite_function(body):
    """One function's body (between its braces): locals, spills and reloads."""
    used = set(WORD.findall(body))
    # (a call out spills and reloads whatever the function names; RL_SPILL of nothing is fine)
    if "esp" not in used and ("RECOMP_ITAIL" in body or "_icall_esp" in body):
        used.add("esp")
    names = [(name, field, ctype) for name, field, ctype in REGISTERS if name in used]
    spill = " ".join("%s = rl_%s;" % (field, name) for name, field, _ in names)
    load = " ".join("rl_%s = %s;" % (name, field) for name, field, _ in names) + " rl_ram = recomp_fast_ram;"
    head = "".join("    %s rl_%s = %s;\n" % (ctype, name, field) for name, field, ctype in names)
    head += "    uint8_t *rl_ram = recomp_fast_ram; (void)rl_ram;\n"
    head += "    (void)0;\n"
    macros = ("#undef RL_SPILL\n#undef RL_LOAD\n#define RL_SPILL() do { %s } while (0)\n"
              "#define RL_LOAD() do { %s } while (0)\n" % (spill, load))
    body = body.replace(REP_STOSD, "RL_REP_STOSD();")
    body = DIRECT_CALL.sub(lambda m: "RL_CALL(%s);" % m.group(1), body)
    body = RETURN.sub("RL_RETURN();", body)
    # (falling off the end returns too)
    return macros, head + body + "    RL_SPILL();\n"


def rewrite_chunk(text):
    anchor = '#include <math.h>\n'
    at = text.find(anchor)
    if at < 0:
        sys.exit("register_locals: a chunk without its includes")
    at += len(anchor)
    out = [text[:at], prelude()]
    position = at
    for match in FUNCTION.finditer(text, at):
        start = match.end()
        end = body_end(text, start)
        macros, body = rewrite_function(text[start:end])
        out.append(text[position:match.start()])
        out.append(macros)
        out.append(text[match.start():start])
        out.append(body)
        position = end
    out.append(text[position:])
    return "".join(out)


def main():
    source, target = Path(sys.argv[1]), Path(sys.argv[2])
    target.mkdir(parents=True, exist_ok=True)
    kept = set()
    for path in sorted(source.iterdir()):
        if not path.is_file():
            continue
        data = path.read_bytes()
        if re.fullmatch(r"recomp_\d{4}\.c", path.name):
            data = rewrite_chunk(data.decode()).encode()
        out = target / path.name
        kept.add(path.name)
        # (a file left as it was keeps its time, so a build after a runtime-only change does not compile the
        # program again)
        if not out.is_file() or out.read_bytes() != data:
            out.write_bytes(data)
    for stale in target.iterdir():
        if stale.is_file() and stale.name not in kept:
            stale.unlink()


if __name__ == "__main__":
    main()
