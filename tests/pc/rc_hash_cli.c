/* rc_hash_cli - Hash do RA de um arquivo de PSP, com o rhash do rcheevos (referência para o pc_sync). */
#include <stdio.h>

#include "rc_consoles.h"
#include "rc_hash.h"

int main(int argc, char **argv)
{
    char hash[33];
    if (argc < 2)
        return 2;
    rc_hash_init_default_cdreader();
    if (!rc_hash_generate_from_file(hash, RC_CONSOLE_PSP, argv[1]))
        return 1;
    printf("%s\n", hash);
    return 0;
}
