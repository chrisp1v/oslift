// The trampoline written over dyld4::Loader::resolveSymbol's first instruction. Nothing
// assembles this file as part of the build: it is the authority for the encodings in
// kHookTemplate (oslift_hookcore.c), so assemble it and read the words out rather than
// working them out by hand.
//
// pacibsp stands in for whatever resolveSymbol's real first instruction is; the installer
// copies the original over it and points Llit at resolveSymbol + 4.
.text
.globl _start
_start:
    cmp  w3, #0
    b.le Lskip
    movn w3, #1
Lskip:
    mov  w5, #1
    pacibsp
    ldr  x16, Llit
    br   x16
Llit:
    .quad 0
