/* config.ini: chaves, valores inválidos, jogo e conquistas desligados. */
#include <string.h>

#include "nt/nt_config.h"
#include "nt/nt_popup.h"
#include "nt_test.h"

static void parse(const char *t, const char *serial, nt_config_t *c)
{
    nt_config_defaults(c);
    nt_config_parse(t, strlen(t), serial, c);
}

int main(void)
{
    nt_config_t c;
    parse("", "ULUS10383", &c);
    NT_CHECK(c.position == 0 && c.lang == NT_LANG_PT && c.duration_s == 4 && !c.game_off && c.n_ach_off == 0);

    parse("# NTrophy\r\nposition=2\r\nlang=en\r\nduration=7  \r\noff=ULUS-10383\r\nach_off=101\nach_off=202\nfoo=1\n",
          "ulus10383", &c);
    NT_CHECK(c.position == 2 && c.lang == NT_LANG_EN && c.duration_s == 7 && c.game_off);
    NT_CHECK(c.n_ach_off == 2 && c.ach_off[0] == 101 && c.ach_off[1] == 202);

    /* Outro jogo, valores fora da faixa e lixo mantêm o padrão. */
    parse("position=9\nlang=fr\nduration=1\nduration=11\nduration=x\noff=ULUS10160\nach_off=0\nach_off=-3\n"
          "position=\noff=ULUS1038\noff=ULUS103830\n", "ULUS10383", &c);
    NT_CHECK(c.position == 0 && c.lang == NT_LANG_PT && c.duration_s == 4 && !c.game_off && c.n_ach_off == 0);

    /* Sem serial: off= não liga nada. Sem \n no fim. */
    parse("off=ULUS10383\nposition=1", NULL, &c);
    NT_CHECK(!c.game_off && c.position == 1);

    /* Limite de ach_off. */
    char big[2048];
    size_t n = 0;
    for (int i = 1; i <= NT_CONFIG_ACH_OFF_MAX + 10; i++) {
        const char *k = "ach_off=";
        while (*k) big[n++] = *k++;
        big[n++] = (char)('0' + i / 10);
        big[n++] = (char)('0' + i % 10);
        big[n++] = '\n';
    }
    nt_config_defaults(&c);
    nt_config_parse(big, n, NULL, &c);
    NT_CHECK(c.n_ach_off == NT_CONFIG_ACH_OFF_MAX && c.ach_off[0] == 1);

    nt_config_defaults(&c);
    nt_config_parse(NULL, 10, "X", &c);
    NT_CHECK(c.duration_s == 4);
    return NT_TEST_RESULT();
}
