/* nt_version.h - Versão do projeto, compartilhada por plugin, gerenciador e testes. */
#ifndef NT_VERSION_H
#define NT_VERSION_H

#define NT_VERSION_MAJOR 0
#define NT_VERSION_MINOR 9
#define NT_VERSION_PATCH 0

#define NT_STR_(x) #x
#define NT_STR(x)  NT_STR_(x)

#define NT_VERSION_STRING \
    NT_STR(NT_VERSION_MAJOR) "." NT_STR(NT_VERSION_MINOR) "." NT_STR(NT_VERSION_PATCH)

/* Marco de desenvolvimento atual (ESPECIFICACAO.md, seção 13). */
#define NT_MILESTONE "beta"

#endif /* NT_VERSION_H */
