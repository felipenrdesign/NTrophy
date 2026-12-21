/*
 * rc_psp_port.h - Incluído à força (-include) em cada arquivo do rcheevos no
 * build do PSP (docs/DECISOES.md, D-029).
 *
 * O plugin é de kernel e não tem libc de usuário. As funções de string e
 * snprintf vêm do SysclibForKernel; malloc, calloc, realloc e free, do heap
 * do plugin (plugin/rc_alloc.c); fmod, de core/port/rc_psp_port.c.
 *
 * As macros de ctype da newlib consultam uma tabela de locale da libc de
 * usuário. Aqui ctype.h é incluído primeiro, e as macros são trocadas por
 * versões ASCII próprias; o include de ctype.h dentro do rcheevos não tem
 * mais efeito por causa da guarda do header.
 */
#ifndef NT_RC_PSP_PORT_H
#define NT_RC_PSP_PORT_H

#include <ctype.h>

#undef isdigit
#undef isalpha
#undef isalnum
#undef isspace
#undef isxdigit
#undef isupper
#undef islower
#undef toupper
#undef tolower

#define isdigit(c)  ((unsigned)((c) - '0') < 10u)
#define isalpha(c)  ((unsigned)(((c) | 0x20) - 'a') < 26u)
#define isalnum(c)  (isdigit(c) || isalpha(c))
#define isspace(c)  ((c) == ' ' || (unsigned)((c) - '\t') < 5u)
#define isxdigit(c) (isdigit(c) || (unsigned)(((c) | 0x20) - 'a') < 6u)
#define isupper(c)  ((unsigned)((c) - 'A') < 26u)
#define islower(c)  ((unsigned)((c) - 'a') < 26u)
#define toupper(c)  (islower(c) ? (c) - 'a' + 'A' : (c))
#define tolower(c)  (isupper(c) ? (c) - 'A' + 'a' : (c))

#endif /* NT_RC_PSP_PORT_H */
