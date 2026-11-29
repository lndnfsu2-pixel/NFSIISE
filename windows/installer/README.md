# NFS2SE Setup (instalador)

Instala o Need for Speed II SE com as 4 versões (NFS2SEN, NFS2SEN-GL, NFS2SEA/glidedash, nfs2se.exe), o launcher
(com a logo) e o pacote pt-BR, **sem conter arquivos do jogo**.

## O que o usuário precisa
1. **O CD original** do Need for Speed II SE: a unidade de CD, um arquivo `.iso` (lido direto pelo `Iso.cs`,
   sem montar) ou uma pasta com os arquivos do CD.
2. **Os dois zips do zaps166** (o instalador avisa e tem os links; também tem um botão que baixa os dois):
   - NFSIISE: `nfs2se-win32-v1.4.0.zip` — https://github.com/zaps166/NFSIISE/releases/tag/v1.4.0
   - NFSIISEN: `Need.For.Speed.II.SE.zip` — https://github.com/zaps166/NFSIISEN/releases/tag/rel-03
   Se os zips estiverem ao lado do instalador ou em Downloads, são achados automaticamente.

## De onde vem cada arquivo instalado
| Origem | Arquivos |
|---|---|
| CD do usuário | `FEDATA`, `GAMEDATA`, `DSETUP.DLL`, `README.TXT`; o resto do CD vai para `tools\cd-original` |
| zips do zaps166 | `NFS2SEN.EXE`, `dsnfs.dll`, `eacnfs.dll` (também como `EACSND.DLL`), `install.win`, `text.*`, `README.md` |
| embutido (nosso) | `ddnfs.dll`, `DDNGL.dll`, `Glide2x.dll` (glidedash), `Glide2x_real.dll` (dgVoodoo2), `nfs2se.exe` (build `cockpit`), `SDL2.dll`, `WSOCK32.dll`, configs, launcher + `launcher\logo.png` + `launcher\shots`, `tools\shims-sdb`, `tools\pt-br` |
| patch sobre o original | `NFS2SEA.EXE` (sobre o do CD), `NFS2SEN-GL.EXE` (sobre o `nfs2sen.exe` do zaps), arquivos de `lang\pt-br` (sobre os .SWE/.QFS/.FSH do CD) |

Os patches (`Delta.cs`, formato `NFD1`) guardam só os bytes novos; o resto é copiado do original do usuário e o
resultado é conferido por MD5. Os `.QFS` do pt-BR são corrigidos na imagem descomprimida e recomprimidos com o
mesmo `Pack` do NFS2Lang (`Qfs.cs`), o que dá exatamente os mesmos bytes. No fim o instalador confere o MD5 de
todos os arquivos (1694 no teste).

## Build
```
powershell -ExecutionPolicy Bypass -File build.ps1 -Cd J:\ [-Game "B:\DEV\NFSIISE 1.4.0"] [-ZapsDir <pasta com os 2 zips>]
```
`-Cd` = CD/ISO montada (só para gerar os patches e o manifesto; nada do CD entra no exe). A pasta do jogo
(`-Game`) é a fonte dos nossos arquivos. Saída: `build\NFS2SE Setup.exe` e `build\NFS2SE Update.exe` (~60 KB cada) + `build\NFS2SE-data.dat`
(o payload, ~16 MB, fica ao lado deles); zip da release com os três.

## Atualização (`NFS2SE Update.exe`, `Update.cs`)
Mesmo payload, compilado com `/define:UPDATE`. Atualiza um jogo já instalado sem CD e sem os zips do zaps166:
reescreve os nossos arquivos (mantém `DDNFS.txt`, `DDNGL.txt`, `glidedash.txt`, `dgVoodoo.conf`, `wsockipx.txt` e os
saves), refaz os arquivos corrigidos a partir dos originais da própria pasta (`*.original` ou o arquivo, conferidos
por MD5) e reaplica o português se estava ativo (install.win sueco + `text.swe.original`). Pasta padrão = registro do
Setup (`InstallLocation`) ou a pasta do próprio exe. Limite: o `NFS2SEA.EXE` só se atualiza com o instalador completo
(o original dele não fica na pasta do jogo). Testado 2026-11-27: instalação simulada "antiga" → 14 arquivos atualizados,
1708 conferidos; segunda execução não muda nada.
```
"NFS2SE Update.exe" /silent [/dest <pasta do jogo>] [/log <arquivo>]
"NFS2SE Update.exe" --shot tela.png
```

## Modo silencioso (testes)
```
"NFS2SE Setup.exe" /silent /source <pasta|.iso> /zaps-se <zip> /zaps-sen <zip> /dest <pasta> [/ptbr] [/noshortcuts] [/noshims] [/log <arquivo>]
"NFS2SE Setup.exe" --shot tela.png
```

## O que a instalação faz além de copiar
- Português do Brasil (opcional, marcado em Windows pt): mesma lógica do `LangPack` do launcher (slot do sueco,
  voz inglesa copiada, `install.win` = swedish).
- Atalhos (área de trabalho e menu Iniciar), `Desinstalar.cmd` e entrada em "Aplicativos instalados" (HKCU).
- Bancos de compatibilidade `NFS2SEN.SDB`/`NFS2SEA.SDB`: só copiados para `tools\shims-sdb` com `LEIA-ME.txt` (o jogador roda `sdbinst` se quiser; o Setup não roda mais, ver Antivírus).
- Configs `DDNFS.txt`/`DDNGL.txt` saem com `Windowed=0` e `WindowSize=` vazio (o resto como na pasta de origem).

Teste 2026-11-26: instalado a partir de `B:\DEV\Need for Speed II SE.iso` em 16 s; 1694 arquivos conferidos;
comparado com `B:\DEV\NFSIISE 1.4.0`: 1699 idênticos, diferenças só em saves/temporários do jogo, `DDNGL.txt`
(janela), `install.win`/`launcher.ini` (escolhas do usuário). NFS2SEN-GL abriu em janela e tocou a abertura.

## Antivírus (2026-11-29, v1.2)
A submissão no RecompLauncher ficou retida no "Virus scan". No VirusTotal o `NFS2SE Setup.exe` v1.1 (payload embutido, 16 MB)
tinha 8/66, inclusive Microsoft `Trojan:Win32/Wacatac.B!ml`, Symantec ML, Elastic, Malwarebytes, SentinelOne; o zip v1.1 4/66.
O CAPA marcava persistência (`sdbinst`) e o Setup ainda chamava `powershell -ExecutionPolicy Bypass` oculto (montar ISO).
Mudanças: ISO lida pelo `Iso.cs` (ISO 9660, sem PowerShell); `sdbinst` removido (LEIA-ME em `tools\shims-sdb`); texto do
`Desinstalar.cmd` veio para o payload (`setup\uninstall-*.cmd`); payload fora do exe (`NFS2SE-data.dat`).
Só tirar PowerShell/sdbinst não mudou nada (continuou 8/66); tirar o payload do exe derrubou para **2/66** (Bkav, SecureAge).
Zip v1.2: 4/66 (Bkav, Google, Malwarebytes heurístico, ZoneAlarm `Mal/PWS-BJ` = `WSOCK32.dll`, já visto em 2026-11-23).
Teste: `/silent` e `/prepare` a partir da ISO desmontada, 1709 arquivos conferidos, 0 problemas.
v1.2 publicada 2026-11-29: `NFS2SE-v1.2-Windows-x86.zip` (Setup, Update, `.dat`) e `NFS2SE-v1.2-ready-files.zip` (só os
nossos arquivos + `release-files\LEIA-ME - README.txt`). O Update agora refaz o `NFS2SEA.EXE` (base `cdbase`, original guardado
como `NFS2SEA.EXE.original`); testado numa pasta montada à mão (CD + zips do zaps + arquivos prontos): 23 gerados, 2ª vez 0.
