# Formatos de arquivo

Todos os inteiros são little-endian. O CRC32 é o IEEE 802.3 (o mesmo do `zlib.crc32` do Python), implementado em `core/src/nt_crc32.c`.

## TROPHY.BIN (versão 1)

Fonte oficial dos troféus, no save data. Código: `core/src/nt_trophy.c`.

| Offset | Tamanho | Campo |
| --- | --- | --- |
| 0 | 4 | magic `NTRP` |
| 4 | 2 | versão = 1 |
| 6 | 2 | flags, reservado: 0 na versão 1 (fica fora do CRC, então é exigido zero) |
| 8 | 4 | quantidade de registros |
| 12 | 4 | CRC32 do corpo (todos os registros) |
| 16 | 28 × n | registros |

Registro (28 bytes):

| Offset | Tamanho | Campo |
| --- | --- | --- |
| 0 | 4 | game_id (ID do jogo no RA; 0 nunca é gravado) |
| 4 | 4 | ach_id (ID da conquista; 0 = Platina do jogo) |
| 8 | 8 | unlock_rtc (segundos do RTC do PSP) |
| 16 | 4 | session_id |
| 20 | 2 | points |
| 22 | 1 | tier: 0 bronze, 1 prata, 2 ouro, 3 platina |
| 23 | 1 | flags: bit0 sincronizado, bit1 assistido por cheat, bit2 rejeitado, bit3 relógio suspeito; bits 4 a 7 = 0 |
| 24 | 4 | CRC32 dos bytes 0 a 23 |

O leitor recusa o arquivo inteiro se qualquer regra falhar: magic, versão, flags do cabeçalho, tamanho exato (`16 + 28 × n`), CRC do corpo, CRC de cada registro, tier ou flags fora do intervalo, ou a mesma chave (game_id, ach_id) duas vezes. Limite: 16.384 registros.

Versões futuras: o campo de versão sobe e `nt_trophy_decode` ganha a migração da versão anterior, testada com um arquivo de exemplo de cada versão.

## journal.bin (versão 1 das entradas)

Escrito só pelo plugin, só por acréscimo. Código: `core/src/nt_journal.c`.

Entrada:

| Offset | Tamanho | Campo |
| --- | --- | --- |
| 0 | 2 | marcador 0x4A4E (bytes `4E 4A`, "NJ") |
| 2 | 1 | versão = 1 |
| 3 | 1 | tipo: 1 sessão, 2 troféu |
| 4 | 2 | tamanho do payload |
| 6 | n | payload |
| 6 + n | 4 | CRC32 dos bytes 0 a 5 + n |

Sessão (payload de 28 bytes): session_id u32, game_id u32, RTC u64 (segundos), tempo monotônico u64 (µs desde o boot), flags u32 (bit0 = módulo de cheats carregado).

Troféu (payload de 32 bytes): os primeiros 24 bytes de um registro do TROPHY.BIN (sem o CRC), mais o tempo monotônico do desbloqueio u64 (µs).

Leitura: entrada com CRC errado ou truncada é ignorada, e o leitor procura o próximo marcador byte a byte. Uma escrita interrompida perde só a última entrada. Entrada válida de versão ou tipo desconhecidos é pulada inteira, o que permite acrescentar tipos sem quebrar leitores antigos.

## Incorporação e recuperação

Código: `core/src/nt_store.c`. Regras:

- Chave (game_id, ach_id). Duplicado: fica o existente; se o do journal for mais antigo e o existente não foi sincronizado, vale o horário do journal.
- Sessão com cheats: troféu assistido. RTC e tempo monotônico divergindo mais de 120 s desde o início da sessão: relógio suspeito.
- O journal não consegue marcar troféus como sincronizados ou rejeitados; isso é só do gerenciador.
- game_id 0: popups de teste do plugin, ignorados.

Gravação: `TROPHY.TMP`, releitura e validação, `TROPHY.BIN` → `TROPHY.BAK`, `TROPHY.TMP` → `TROPHY.BIN`. Depois, `journal.bin` → `journal.old`.

Leitura: `TROPHY.BIN`; se inválido, `TROPHY.TMP`; se inválido, `TROPHY.BAK` mais `journal.old`; se também inválido, só `journal.old`. Em todos os casos o `journal.bin` é incorporado em seguida. O teste `test_store` derruba a energia em cada operação de arquivo da incorporação e confere que nenhum troféu se perde.

## .set e index.dat (versão 1)

Texto UTF-8, uma linha por item, campos separados por TAB, fim de linha LF ou CRLF. Linhas vazias e começando com `#` são ignoradas. Código: `core/src/nt_set.c`. Gerados por `tools/ra_json_to_set.py` ou `tools/conversor.html` a partir da API do RA.

`sets/<game_id>.set`:

```text
V  1
G  <game_id>  <título do jogo>  <hash_ra ou ->  <versão do conjunto>
A  <ach_id>  <pontos>  <título>  <descrição>  <badge>  <mem_addr do rcheevos>
```

`index.dat`:

```text
V  1
I  <serial>  <game_id>  <arquivo .set>
```

O serial é comparado sem hífen e sem diferenciar maiúsculas (`ULUS-10160` = `ULUS10160`). O nome do arquivo não pode ter `/`, `\`, `:` nem `..`. Linhas mal formadas são ignoradas e contadas; uma linha `V` com versão desconhecida recusa o arquivo.

## hashes.dat e entrada "jogo" do journal

`PSP/COMMON/NTROPHY/hashes.dat`, gerado por `pc_sync catalogo` a partir do `hashlibrary` do RA:

```text
V  1
H  <md5 do RA, 32 hex minúsculos>  <game_id>
```

O plugin lê em blocos de 1 KB (`nt_hashlist_lookup`), sem carregar o arquivo inteiro.

Journal, tipo 3 (jogo identificado), payload de 52 bytes: serial (16 bytes, terminado em 0), hash (32 caracteres hex, sem terminador), game_id u32. A incorporação de troféus ignora; o gerenciador e o `pc_sync` acrescentam o serial ao `index.dat`. Leitores antigos pulam a entrada pelo tipo desconhecido.

## config.ini

Texto, uma chave por linha (`chave=valor`), em `PSP/COMMON/NTROPHY/`. Sem versão nem CRC: é editável à mão, e qualquer linha inválida só faz o plugin usar o padrão daquela chave (`core/src/nt_config.c`, testado em `tests/test_config.c`). Nunca guarda segredos.

| Chave | Valores | Padrão | Quem escreve |
| --- | --- | --- | --- |
| `position` | 0 esquerda, 1 direita, 2 topo central, 3 base central | 0 | gerenciador |
| `lang` | `pt`, `en` | `pt` | gerenciador |
| `duration` | 2 a 10 (segundos do popup parado) | 4 | à mão, por enquanto |
| `off` | serial do jogo, repetível | — | à mão, por enquanto |
| `ach_off` | ID da conquista no RA, repetível, até 64 | — | à mão, por enquanto |

O gerenciador reescreve só `position` e `lang` e mantém as outras linhas.

## PROFILE.BIN (versão 2)

Em `PSP/SAVEDATA/NTRO00001DATA/`, 176 bytes, little-endian (`core/src/nt_profile.c`, testado em `tests/test_profile.c`):

| Offset | Tamanho | Campo |
| --- | --- | --- |
| 0 | 4 | `NTPF` |
| 4 | 2 | versão (2; a 1 ainda é lida) |
| 6 | 2 | reservado |
| 8 | 4 | envio ao RA ligado (0 ou 1) |
| 12 | 32 | usuário do RA, UTF-8 com NUL |
| 44 | 64 | token cifrado |
| 108 | 64 | Web API Key cifrada |
| 172 | 4 | CRC-32 dos 172 bytes anteriores |

Bloco cifrado (`core/src/nt_secret.c`): byte 1, nonce de 12, tag GCM de 16 e 35 bytes de texto cifrado (o texto completado com zeros). 64 zeros = vazio. AES-256-GCM com chave SHA-256("NTrophy PROFILE v2" + OpenPSID) e o nome do campo (`token` ou `key`) como dado autenticado. Na versão 1 os dois campos eram texto com NUL.

