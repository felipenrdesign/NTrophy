# Plano do M6: sincronização no PSP pelo Wi-Fi

Critério de aceitação (seção 13): sincronização por Wi-Fi no PSP-3000 sem travar, com os erros de rede tratados. Tudo roda no gerenciador (EBOOT, modo usuário). O plugin não muda.

## Etapas

| Etapa | Entrega | Como se valida |
| --- | --- | --- |
| M6.1 Conexão | `sceUtilityNetconf` para escolher o Wi-Fi (pspsdk `src/utility/psputility_netconf.h:51`); mbedTLS 3.6.8 compilado para o EBOOT; TLS 1.2 com verificação do certificado; NTP se o ano do relógio estiver errado; tela "Testar conexão" com tempo do handshake e memória usada | Host: cliente TLS contra servidor local com certificado válido, errado e expirado. PSP: roteiro com o resultado na tela e no `manager.log` |
| M6.2 Conta e conjuntos | Login pelo teclado do sistema (OSK); token cifrado com AES-GCM e chave derivada do OpenPSID (pspsdk `src/openpsid/pspopenpsid.h:24`); download de conjuntos e ícones pelo `rc_api_*` | Host: mesmas respostas do servidor falso de `tests/test_pc_sync.py`. PSP: login e download de um conjunto |
| M6.3 Envio e amigos | Envio com as regras de `tools/pc_sync/sync.py` (sem cheat, sem Platina, sem o aviso do RA); lista de amigos | Host: servidor falso. PSP: só depois da aprovação do RA |

## Decisões

Tomadas em 23/12/2026 (D-043): entropia pela opção A (`sctrlKernelRand` do ARK) e 9 raízes embutidas com `cacert.pem` opcional no cartão.

## Andamento

- **M6.1:** código pronto e testado no host (`tests/test_tls.py`, `tests/test_net.c`); falta o roteiro no PSP (`docs/TESTE_M6.md`).
- **M6.2:** login, perfil cifrado e download de catálogo, conjuntos e ícones prontos e testados no host (D-044); falta o roteiro no PSP (`docs/TESTE_M6.md`, testes 3 e 4).
- **M6.3:** envio, depois da aprovação do RA.

## Riscos

- Memória: TLS 1.2 com certificado RSA de 2048 bits costuma usar de 60 a 100 KB de heap; o orçamento da seção 11 é de cerca de 60 KB por sessão. Medir já na M6.1.
- Tempo: o handshake pode levar alguns segundos a 333 MHz. A tela mostra o progresso e a interface não trava.
- Relógio: com o ano errado, o certificado parece inválido. NTP antes da verificação.
- Build: o submódulo `third_party/mbedtls` (3.6.8) tem o submódulo `framework`, que não clona nesta sandbox; o build do PSP continua só no CI.
