; Star-HV x64 external VMMCALL helper for MSVC (MASM / ml64)
;
; Assemble with:
;   ml64.exe /c /Fo star_vmmcall.obj star_vmmcall.asm
;
; Use this helper by defining -DSTAR_HV_USE_EXTERNAL_ASM when compiling
; projects with Control Flow Guard (/guard:cf) or strict W^X / CET policies.
;
; Prototype in sdk/api.h:
;   typedef struct StarRawRegs {
;       uint64_t rax; // +0x00 (in: command word, out: status)
;       uint64_t rdi; // +0x08 (in: arg1)
;       uint64_t rsi; // +0x10 (in: arg2)
;       uint64_t rdx; // +0x18 (in: arg3, out: reply value)
;       uint64_t r8;  // +0x20 (in: arg4)
;       uint64_t r9;  // +0x28 (in: arg5)
;       uint64_t rcx; // +0x30 (out: reply extent)
;   } StarRawRegs;
;
; void star_vmmcall_asm(StarRawRegs *regs);  // RCX = regs

OPTION CASEMAP:NONE

.CODE

star_vmmcall_asm PROC FRAME
    push    rdi
    .pushreg rdi
    push    rsi
    .pushreg rsi
    push    rcx
    .pushreg rcx
    .endprolog

    mov     rax, QWORD PTR [rcx + 00h]
    mov     rdi, QWORD PTR [rcx + 08h]
    mov     rsi, QWORD PTR [rcx + 10h]
    mov     rdx, QWORD PTR [rcx + 18h]
    mov     r8,  QWORD PTR [rcx + 20h]
    mov     r9,  QWORD PTR [rcx + 28h]

    vmmcall

    mov     r11, QWORD PTR [rsp]
    mov     QWORD PTR [r11 + 00h], rax
    mov     QWORD PTR [r11 + 18h], rdx
    mov     QWORD PTR [r11 + 30h], rcx

    pop     rcx
    pop     rsi
    pop     rdi
    ret
star_vmmcall_asm ENDP

END
