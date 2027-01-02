#include <stddef.h>

#include "lunyx_trace_stub.h"

_Static_assert(offsetof(LunyxTraceFrame, gp) == 0, "frame gp");
_Static_assert(offsetof(LunyxTraceFrame, xmm) == 48, "frame xmm");
_Static_assert(offsetof(LunyxTraceFrame, stack) == 176, "frame stack");
_Static_assert(offsetof(LunyxTraceFrame, ret_gp) == 240, "frame ret_gp");
_Static_assert(offsetof(LunyxTraceFrame, ret_xmm) == 256, "frame ret_xmm");
_Static_assert(offsetof(LunyxTraceFrame, slot) == 288, "frame slot");
_Static_assert(sizeof(LunyxTraceFrame) == 304, "frame size");
_Static_assert(LUNYX_TRACE_SLOTS == 32, "entry table below has 32 entries");

__attribute__((visibility("hidden"), used))
LunyxTraceEnterFn lunyx_trace_enter_ptr;
__attribute__((visibility("hidden"), used))
LunyxTraceLeaveFn lunyx_trace_leave_ptr;

extern char lunyx_trace_entries[] __attribute__((visibility("hidden")));

#define E(n) ".p2align 4\n movl $" #n ", %r11d\n jmp lunyx_trace_common\n"

/* Alinhamento: na entrada rsp = 16k+8. push rbp deixa 16k; o frame (304) e as
 * 8 palavras empilhadas (64) mantem 16 bytes em cada call. CFI completo para
 * que excecoes gerenciadas (C++ throw no IL2CPP) atravessem a entrada. */
__asm__(
    ".pushsection .text\n"
    ".p2align 4\n"
    ".hidden lunyx_trace_entries\n"
    "lunyx_trace_entries:\n"
    E(0) E(1) E(2) E(3) E(4) E(5) E(6) E(7)
    E(8) E(9) E(10) E(11) E(12) E(13) E(14) E(15)
    E(16) E(17) E(18) E(19) E(20) E(21) E(22) E(23)
    E(24) E(25) E(26) E(27) E(28) E(29) E(30) E(31)
    ".p2align 4\n"
    ".hidden lunyx_trace_common\n"
    "lunyx_trace_common:\n"
    ".cfi_startproc\n"
    "push %rbp\n"
    ".cfi_def_cfa_offset 16\n"
    ".cfi_offset %rbp, -16\n"
    "mov %rsp, %rbp\n"
    ".cfi_def_cfa_register %rbp\n"
    "sub $304, %rsp\n"
    "mov %rdi, 0(%rsp)\n"
    "mov %rsi, 8(%rsp)\n"
    "mov %rdx, 16(%rsp)\n"
    "mov %rcx, 24(%rsp)\n"
    "mov %r8, 32(%rsp)\n"
    "mov %r9, 40(%rsp)\n"
    "movups %xmm0, 48(%rsp)\n"
    "movups %xmm1, 64(%rsp)\n"
    "movups %xmm2, 80(%rsp)\n"
    "movups %xmm3, 96(%rsp)\n"
    "movups %xmm4, 112(%rsp)\n"
    "movups %xmm5, 128(%rsp)\n"
    "movups %xmm6, 144(%rsp)\n"
    "movups %xmm7, 160(%rsp)\n"
    "movq %r11, 288(%rsp)\n"
    "movq $0, 296(%rsp)\n"
    "mov 16(%rbp), %rax\n  mov %rax, 176(%rsp)\n"
    "mov 24(%rbp), %rax\n  mov %rax, 184(%rsp)\n"
    "mov 32(%rbp), %rax\n  mov %rax, 192(%rsp)\n"
    "mov 40(%rbp), %rax\n  mov %rax, 200(%rsp)\n"
    "mov 48(%rbp), %rax\n  mov %rax, 208(%rsp)\n"
    "mov 56(%rbp), %rax\n  mov %rax, 216(%rsp)\n"
    "mov 64(%rbp), %rax\n  mov %rax, 224(%rsp)\n"
    "mov 72(%rbp), %rax\n  mov %rax, 232(%rsp)\n"
    "mov %rsp, %rdi\n"
    "call *lunyx_trace_enter_ptr(%rip)\n"
    "mov %rax, %r11\n"
    "mov 0(%rsp), %rdi\n"
    "mov 8(%rsp), %rsi\n"
    "mov 16(%rsp), %rdx\n"
    "mov 24(%rsp), %rcx\n"
    "mov 32(%rsp), %r8\n"
    "mov 40(%rsp), %r9\n"
    "movups 48(%rsp), %xmm0\n"
    "movups 64(%rsp), %xmm1\n"
    "movups 80(%rsp), %xmm2\n"
    "movups 96(%rsp), %xmm3\n"
    "movups 112(%rsp), %xmm4\n"
    "movups 128(%rsp), %xmm5\n"
    "movups 144(%rsp), %xmm6\n"
    "movups 160(%rsp), %xmm7\n"
    "pushq 72(%rbp)\n"
    "pushq 64(%rbp)\n"
    "pushq 56(%rbp)\n"
    "pushq 48(%rbp)\n"
    "pushq 40(%rbp)\n"
    "pushq 32(%rbp)\n"
    "pushq 24(%rbp)\n"
    "pushq 16(%rbp)\n"
    "call *%r11\n"
    "add $64, %rsp\n"
    "mov %rax, 240(%rsp)\n"
    "mov %rdx, 248(%rsp)\n"
    "movups %xmm0, 256(%rsp)\n"
    "movups %xmm1, 272(%rsp)\n"
    "mov %rsp, %rdi\n"
    "call *lunyx_trace_leave_ptr(%rip)\n"
    "mov 240(%rsp), %rax\n"
    "mov 248(%rsp), %rdx\n"
    "movups 256(%rsp), %xmm0\n"
    "movups 272(%rsp), %xmm1\n"
    "leave\n"
    ".cfi_def_cfa %rsp, 8\n"
    "ret\n"
    ".cfi_endproc\n"
    ".popsection\n"
);

void lunyx_trace_stub_set_handlers(LunyxTraceEnterFn enter,
                                   LunyxTraceLeaveFn leave)
{
    lunyx_trace_leave_ptr = leave;
    __atomic_store_n(&lunyx_trace_enter_ptr, enter, __ATOMIC_SEQ_CST);
}

void *lunyx_trace_stub_entry(unsigned slot)
{
    if (slot >= LUNYX_TRACE_SLOTS)
        return NULL;
    return lunyx_trace_entries + (size_t)slot * 16;
}
