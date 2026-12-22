# Plano do M6: sincronização no PSP pelo Wi-Fi

Critério de aceitação (seção 13): sincronização por Wi-Fi no PSP-3000 sem travar, com os erros de rede tratados. Tudo roda no gerenciador (EBOOT, modo usuário). O plugin não muda.

## Etapas

| Etapa | Entrega | Como se valida |
| --- | --- | --- |
| M6.1 Conexão | `sceUtilityNetconf` para escolher o Wi-Fi (pspsdk `src/utility/psputility_netconf.h:51`); mbedTLS 3.6.8 compilado para o EBOOT; TLS 1.2 com verificação do certificado; NTP se o ano do relógio estiver errado; tela "Testar conexão" com tempo do handshake e memória usada | Host: cliente TLS contra servidor local com certificado válido, errado e expirado. PSP: roteiro com o resultado na tela e no `manager.log` |
| M6.2 Conta e conjuntos | Login pelo teclado do sistema (OSK); token cifrado com AES-GCM e chave derivada do OpenPSID (pspsdk `src/openpsid/pspopenpsid.h:24`); download de conjuntos e ícones pelo `rc_api_*` | Host: mesmas respostas do servidor falso de `tests/test_pc_sync.py`. PSP: login e download de um conjunto |
| M6.3 Envio e amigos | Envio com as regras de `tools/pc_sync/sync.py` (sem cheat, sem Platina, sem o aviso do RA); lista de amigos | Host: servidor falso. PSP: só depois da aprovação do RA |

## Decisões pendentes

### Entropia do TLS

O mbedTLS precisa de uma fonte de aleatoriedade forte para as chaves da sessão.

- **A. `sctrlKernelRand` do ARK (recomendada).** O ARK já exporta para modo usuário uma função que usa o gerador do KIRK, o chip de criptografia do PSP (ARK-4 `core/systemctrl/src/sctrl.c:239`, comando 0xE; `common/include/systemctrl.h:123`; `libs/SystemCtrlForUser/SystemCtrlForUser.S:48`, NID 0xB364FBB4). Cada chamada dá 4 bytes; 8 chamadas dão os 32 bytes da semente, misturados com o relógio. Não precisa de módulo de kernel próprio. Depende do ARK, que já é requisito do projeto.
- **B. Módulo de kernel pequeno**, carregado pelo gerenciador com `kuKernelLoadModule` (`common/include/kubridge.h:48`), chamando o KIRK direto. Mesma qualidade que A, com um PRX a mais para instalar, manter e testar.
- **C. Só fontes de modo usuário** (relógios, contadores, entrada do usuário). Mais simples, porém fraca: no PSP essas fontes são previsíveis.

### Certificados

- **Proposta:** o CI, que tem internet, baixa a cadeia atual de `retroachievements.org` e embute só as autoridades raiz no EBOOT. Um `PSP/COMMON/NTROPHY/cacert.pem` no cartão, se existir, substitui as embutidas, para atualizar sem novo pacote. O `pc_sync` pode copiar esse arquivo.
- **Alternativa:** embutir o bundle da Mozilla inteiro (cerca de 200 KB). Continua valendo se o RA trocar de autoridade, mas ocupa memória e deixa o arranque mais lento.

## Riscos

- Memória: TLS 1.2 com certificado RSA de 2048 bits costuma usar de 60 a 100 KB de heap; o orçamento da seção 11 é de cerca de 60 KB por sessão. Medir já na M6.1.
- Tempo: o handshake pode levar alguns segundos a 333 MHz. A tela mostra o progresso e a interface não trava.
- Relógio: com o ano errado, o certificado parece inválido. NTP antes da verificação.
- Build: o submódulo `third_party/mbedtls` (3.6.8) tem o submódulo `framework`, que não clona nesta sandbox; o build do PSP continua só no CI.
