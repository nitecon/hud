/* hud's own style sheet, assets/hud.json, as the bytes from
   session_hud_sheet up to session_hud_sheet_end.

   It is copied in with .incbin, as the font is in src/text/font.c.
   SESSION_SHEET_PATH is its absolute path, set by CMakeLists.txt. Nothing
   else belongs in this file, since it changes the assembler's section. */

#define SESSION_STRING(x) #x
#define SESSION_EXPAND(x) SESSION_STRING(x)
#define SESSION_SYMBOL(name) SESSION_EXPAND(__USER_LABEL_PREFIX__) #name

#if defined(__APPLE__)
#define SESSION_SECTION ".const"
#elif defined(_WIN32)
#define SESSION_SECTION ".section .rdata,\"dr\""
#else
#define SESSION_SECTION ".section .rodata"
#endif

__asm__(SESSION_SECTION "\n"
        ".globl " SESSION_SYMBOL(session_hud_sheet) "\n"
        SESSION_SYMBOL(session_hud_sheet) ":\n"
        ".incbin \"" SESSION_SHEET_PATH "\"\n"
        ".globl " SESSION_SYMBOL(session_hud_sheet_end) "\n"
        SESSION_SYMBOL(session_hud_sheet_end) ":\n");
