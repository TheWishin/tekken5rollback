# System and trap instructions

The reference model uses the instruction entries of the *EE Core Instruction
Set Manual* and the CP0 Status, EPC, ErrorEPC and exception descriptions in the
*EE Core User's Manual*. These are architectural expectations from prior
knowledge. No copy of the manuals was found in the local project and no
online lookup was used. The tests distinguish an architectural result from a
call to a high-level emulation (HLE) boundary.

## Paths

All names below are decoded in `engine/recomp/r5900.cpp`. The two execution
columns refer to `engine/recomp/codegen.cpp` and `engine/runtime/src/interp.cpp`.
Runtime files are relative to `engine/runtime/src`.

| Instructions | Decoder | Generated code | Fallback interpreter | Runtime |
| --- | --- | --- | --- | --- |
| TGE, TGEU, TLT, TLTU, TEQ, TNE | kSpecial | simple, inline predicate | simple, inline predicate | dispatch.cpp trap |
| TGEI, TGEIU, TLTI, TLTIU, TEQI, TNEI | kRegimm | simple, inline predicate | simple, inline predicate | dispatch.cpp trap |
| SYSCALL | kSpecial | simple, flush and check return PC | interpret and simple | kernel.cpp syscall, kernel::handle_syscall |
| BREAK | kSpecial | simple | simple | dispatch.cpp breakpoint |
| SYNC | kSpecial | simple, empty | simple, empty | none |
| CACHE, PREF | kPrimary | simple, empty | simple, empty | none |
| MFC0 | decode_cop0 | simple, set_w | simple, set_w | kernel.cpp mfc0, ps2/generated.hpp set32 |
| MTC0 | decode_cop0 | simple | simple | kernel.cpp mtc0 |
| EI, DI | decode_cop0 | simple | simple | kernel.cpp set_interrupts |
| ERET | decode_cop0 | write_unit, dispatch | interpret, dispatch | kernel.cpp eret |
| TLBR, TLBWI, TLBWR, TLBP | decode_cop0 | simple, stop | simple, default stop | dispatch.cpp stop |

## Expected behavior and limits

* The six comparisons in table order are signed greater-or-equal, unsigned
  greater-or-equal, signed less-than, unsigned less-than, equal and unequal.
  Each uses low 64 bits. An immediate is sign-extended to 64 bits **before**
  the comparison even for the unsigned variants. For example, +1 against
  -1 raises TGE, TLTU and TNE. A true predicate raises Trap (ExcCode 13).
  No general register is written. Comparing a register with itself is legal.
* BREAK and SYSCALL request exceptions 9 and 8 respectively. Their embedded
  code field does not change the exception kind. This runtime reports BREAK
  and TRAP to stderr and handles SYSCALL via HLE with the next PC already
  installed. The tests check the event at the instruction PC. They do not
  model entry to a kernel exception vector, pending interrupts or a BIOS.
* SYNC orders prior work, CACHE selects a cache operation and PREF supplies a
  prefetch hint. No GPR output is expected. A single-threaded test sees
  register preservation only. Cache tags, visibility and timing are untested.
* MFC0 sign-extends a CP0 word into bits 63..0 and leaves bits 127..64
  untouched. GPR zero discards the transfer. MTC0 samples only bits 31..0,
  including a zero read from GPR zero. The numeric CP0 and GPR indices denote
  separate banks. Count is time dependent and PRId is implementation specific.
  Generic register writes do not establish correct masks for every CP0 field.
* In kernel mode EI sets and DI clears only Status.EIE (bit 16). Repeating
  either is idempotent. The helper does not check the privilege or EDI gate.
  ERET has no delay slot. When ERL is set, clear ERL and jump to ErrorEPC,
  preserving EXL. Otherwise clear EXL and jump to EPC.
* TLBR reads an indexed mapping into CP0, TLBWI writes by Index, TLBWR by
  Random and TLBP probes for a match and updates Index or its failure bit.
  The engine lacks a TLB implementation. These cases test only the explicit
  unsupported-instruction boundary. They cannot establish hardware behavior.
