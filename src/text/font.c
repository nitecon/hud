/* The embedded Inter Regular font, third_party/inter/Inter-Regular.ttf, as
   the bytes from text_inter up to text_inter_end.

   The assembler copies the file in with .incbin, which is fast and works with
   every Clang that builds hud. TEXT_INTER_PATH is its absolute path, set by
   CMakeLists.txt. Nothing else belongs in this file, since it changes the
   assembler's section. */

#define TEXT_STRING(x) #x
#define TEXT_EXPAND(x) TEXT_STRING(x)
#define TEXT_SYMBOL(name) TEXT_EXPAND(__USER_LABEL_PREFIX__) #name

#if defined(__APPLE__)
#define TEXT_SECTION ".const"
#elif defined(_WIN32)
#define TEXT_SECTION ".section .rdata,\"dr\""
#else
#define TEXT_SECTION ".section .rodata"
#endif

__asm__(TEXT_SECTION "\n"
        ".balign 16\n"
        ".globl " TEXT_SYMBOL(text_inter) "\n"
        TEXT_SYMBOL(text_inter) ":\n"
        ".incbin \"" TEXT_INTER_PATH "\"\n"
        ".globl " TEXT_SYMBOL(text_inter_end) "\n"
        TEXT_SYMBOL(text_inter_end) ":\n");
