# Status (atualizado 2026-11-22)

Resumo curto. Detalhes técnicos por tema (endereços, causas, capturas): `DETAILS.md` (índice no topo). Diário: `HISTORY.md`.
Pasta do jogo: `B:\DEV\NFSIISE 1.4.0` (nada dela vai para git).

## As 4 versões
- `NFS2SEN.EXE` — software (o do zaps), apresentado pelo `ddnfs.dll` (SDL_Renderer), fonte `B:\DEV\src-zaps\ddnfs-43`. Config: `DDNFS.txt` (pasta do jogo).
- `NFS2SEN-GL.EXE` — software + 3D em OpenGL ("sentinela"), `DDNGL.dll`, este repo. Config: `DDNGL.txt`; log `NFS2SEN-GL.log`.
- `NFS2SEA.EXE` — 3dfx original via proxy `Glide2x.dll` (glidedash, `B:\DEV\nfs-recompiled\glidedash`) + dgVoodoo. Config: `glidedash.txt` + `dgVoodoo.conf`.
- `nfs2se.exe` — build do zaps166 Glide→OpenGL com nossas correções (repo `B:\DEV\src-zaps\NFSIISE`, branch `cockpit`). Config: `%AppData%\.nfs2se\nfs2se.conf` (modelo `nfs2se.conf.template` na pasta do jogo).
- Extras: launcher `NFS2SE Launcher.exe` (repo `B:\DEV\src-zaps\NFS2Launcher`) e pacote de idioma (`B:\DEV\src-zaps\NFS2Lang`).
- Tudo testado na RTX 5070 Ti, 3840x2160; 64 fps (limite do jogo) nos de software.

## Funciona
**Vídeo / widescreen / janela**
- Hor+ (`AspectRatio=16:9`, 16:10, 21:9...; 4:3 = original) nos 4 (SEN/SEN-GL `DDNFS.txt`/`DDNGL.txt`, SEA `glidedash.txt`, nfs2se `nfs2se.conf`); cenas sem distorção, HUD/menus esticados. Cortes laterais de pista/carros/quads ajustados (no SEN: `horplus.c`). -> DETAILS "Widescreen Hor+", "Corte lateral".
- Modo janela (`Windowed=0|1`, `WindowSize=LxA`) no NFS2SEN e NFS2SEN-GL; o nfs2se usa `StartInFullScreen` + Alt+Enter. -> DETAILS "Modo janela".
- Resolução da tela cheia `FullScreenSize=LxA` (desenha nesse tamanho e amplia para o monitor) no NFS2SEN-GL, nfs2se.exe e NFS2SEA; launcher mostra só a linha do modo escolhido. -> DETAILS "FullScreenSize".
- Contorno escuro em objetos e lanternas da IA piscando no NFS2SEN-GL corrigidos: o quadro é apresentado só depois que o jogo termina de copiar todas as faixas da imagem. -> DETAILS "Contorno escuro".
- Carros da IA com painel/lanternas aos pedaços e buracos (asfalto) nas versões software: `CarDetailDistance` (launcher "carro detalhado", padrão 25 m) separa a distância do carro detalhado da distância da pista (de longe a ordenação do jogo falha). Corte das hastes laterais desligado (abria buracos nos muros). -> DETAILS "Carros da IA piscando".
- Tela preta de 1 quadro no NFS2SEN-GL: quadro de corrida sem geometria não é apresentado (fica o anterior). -> DETAILS "Tela preta".
- Filtro anisotrópico até 16x (nfs2se `Anisotropy`, NFS2SEN-GL `TextureFilter`), ampliação xBR 2x/4x das texturas (nfs2se `TextureUpscale`) e nitidez CAS (`Sharpen`, nos dois). NFS2SEA: dgVoodoo/Glide não permite. -> DETAILS "Filtro de texturas".
- Brilho F10 no software (gama 1,0..2,3; Shift+F10 desce) e teclas F1-F12 iguais ao 3dfx (exceções: F1/F2). -> DETAILS "Teclas de função".

**3D em OpenGL (NFS2SEN-GL)**
- Menus, corrida, perseguição, cockpit e split screen com o 3D na GPU (~1000-2600 polígonos/quadro, 0 por software). Fallback `NFS2_SOFTWARE_3D=1` (~19 fps).
- Textura com perspectiva correta (faixa de pedestres, prédios, faixas), vértices exatos, emendas sem salto, sem frestas na pista distante nem furos nos carros da IA, bandeirolas e lanternas inteiras. -> DETAILS "Linhas retas", "Emendas", "Frestas", "Bandeirolas".
- Fumaça e sombras/marcas de pneu como no software (overlay), contornos pretos removidos, filtro de distância ("mipmap" no shader, `NFS2_GL_MIP=0` desliga). -> DETAILS "Linhas retas", "Corte lateral...".

**Cockpit (3dfx: NFS2SEA via glidedash e nfs2se.exe; SEN tem o seu original)**
- Painel do carro do jogador na câmera pára-choque, horizonte ajustado; moldura do retrovisor `mirr` não é mais desenhada (nfs-recompiled 87bd618; nfs2se igual).
- Painéis F355 (dsh02) e Nazca (dsh09) (descompressor Huffman do jogo), cor do carro no Mustang/capô do GT1, LCD digital do Indigo, marcha do F355, painel sob o retrovisor. Usuário testou LCD, cor do Mustang e capô do GT1. -> DETAILS "Cockpit: F355...".

**LOD / detalhe**
- `DetailLevel=0..3` (padrão 3) igual nas 4 versões (distância da pista, polígonos, modelo alto do carro); split screen usa os valores de um jogador; retrovisor original. -> DETAILS "Distância de desenho e LOD".

**Luz de freio (só nfs2se.exe)**
- `BrakeGlow=0|1|2` no `nfs2se.conf` (2 = lâmpada + halo, padrão); linha no launcher. Commitado (NFSIISE feaaf1f). -> DETAILS "Luz de freio".

**Truques (cheats.txt) e chuva — nas 4 versões**
- Trânsito em todos os modos (`TRAFFIC=0|1|2`, launcher "Trânsito nos modos"): 1 força trânsito também com full grid, tournament e knockout (máx. 12 carros; Proving Grounds sem). Usuário viu trânsito em full grid. -> DETAILS "Trânsito em todos os modos".
- Launcher seção "truques" escreve `cheats.txt`: PIONEER SLIP MAD RAIN CHASE KCJONES ROADRAGE RUSHHOUR SLOT HOLLYWOOD BOMBER FZR2000 TOMBSTONE e `SPECIAL=...`. Desbloqueios persistem no `config.dat`; efeitos são reaplicados a cada entrada no menu principal. Testados nas 4 (log, memória e captura). -> DETAILS "Cheats".
- RAIN: no SEN-GL funciona (gotas sobre o 3D; o relato antigo de "gotas somem" era erro de momento); nas 3dfx força chuva em TODAS as pistas pela tabela de clima por pista (testado em Mediterraneo no nfs2se e no SEA). -> DETAILS "Chuva".

**Launcher e idiomas**
- Launcher escolhe a versão e edita os arquivos de config acima, `install.win` (idioma), `wsockipx.txt`; textos em 7 idiomas; capturas em `<jogo>\launcher\shots`. -> DETAILS "Launcher".
- Prints do launcher refeitas em 2026-11-22: Mystic Peaks + McLaren F1, uma por valor de opção, recortadas onde a opção age (`tools\lshot_batch.ps1` + `NFS2Launcher\shots.ps1`). **Falta o NFS2SEA** (só com o usuário presente: em tela cheia ele travou o PC) e a resolução da tela cheia. -> DETAILS "Launcher", `shots\lshot2\HANDOFF_PRINTS.md`.
- Português do Brasil no slot do sueco (`text.swe`, pasta `lang`; fonte NFS2Lang; "LangPack" no launcher).

**Controle, som, rede**
- Controle Xbox (virtual, ViGEmBus) até a corrida nos 4; mapeado no menu do jogo (one player e split). Som ok. Mouse dos menus ok em 4:3.

## Quebrado / limitações (e por quê)
- Split screen (SEN-GL): retângulo de imagem antiga acima do quadro RECORD da metade de baixo (~0..85 x 400..443) após trocar a câmera do player two; não é polígono, não comparado com o software.
- Céu, painel, HUD e retrovisores ficam em 640x480; iluminação por polígono ignorada no GL.
- Céu Glide no SEN-GL: protótipo reprovado (`src\glsky.c`, desligado): montanhas somem às vezes (recortar segmento em vez de descartar) e "andam com o carro" (matriz de um quadro atrasado ou balanço da câmera). Opção `GlideSky` fora do `DDNGL.txt` e do launcher.
- Buffer 640x70 (retrovisor?, ~440 polígonos/quadro por software) ainda não vai ao GL: falta achar onde é copiado ao quadro.
- Modo 7 (polígono translúcido) aditivo aproximado; sem mipmap de hardware (o filtro de distância mascara).
- Faixa lilás/"chão" nas bordas Hor+ novas: fim do corredor de terreno da pista (limite do jogo, só há os blocos da lista de visibilidade). Acima de ~1000 m de distância de desenho nada ganha; > ~2896 m estoura; polígonos > 8000 não testados.
- Acelerador parcial (gatilho 35 %) quase não move o carro (nos 3 primeiros); no nfs2se.exe após F11 o carro não acelerou em 4 s. Não investigados.
- Game type (one player/split) volta para one player ao reabrir o jogo.
- Cheats: SPECIAL/flags trocados com o jogo aberto só valem após novo início do frontend; não fazemos som/mensagem do PIONEER nem seleção de carro/pista. Efeito visual de SLIP, CHASE, ROADRAGE, RUSHHOUR não confirmado (flags conferidas na RAM). RAIN=0 após 1 com o jogo aberto e rede/split nos cheats não testados.
- Chuva 3dfx: com RAIN=1 o Mystic Peaks também chove (testado no nfs2se); Pacific Spirit/Last Resort/North Country/Outback/Monolithic não vistos em jogo; o efeito tipo 2 original do Mystic Peaks (provável neve) nunca foi visto.
- LAN entre dois PCs e controle físico não testados (código de rede/entrada intocado). Opção "Steam Xbox Controller" pode tomar o jogador 1 do vpad.
- Não testado em jogo: split screen e DetailLevel 1-2; NFS2SEN.EXE com o corte por quad (`ddnfs.dll.pre-quad`); Shift+F10 e NFS2SEA+dgVoodoo no brilho; carro adversário entrando pela borda lateral; split em 21:9; Mustang/LCD andando validado só pelo usuário.
- Tela cheia no nfs2se.exe não deixa capturar a tela (use janela). `tools\race.ps1` só acha o RACE com imagem esticada/16:9 (`-Aspect 1.333` ou `2.333` com barras).
- Testes: a pista não fica salva entre aberturas; saves/configs diferem por exe (confira o ícone da pista no menu).
- NFS2SEA em tela cheia travou o PC (2026-11-22): não foi driver/kernel (sem TDR; Windows vivo até o logoff das 10:10), e sim o travamento de abertura (~1/3) do NFS2SEA em tela cheia exclusiva (provavelmente favorecido por reabrir 4 s depois de matar outro NFS2SEA em tela cheia), com o `lshot.ps1` preso 5 h numa captura sem tempo limite. Feito: vigia no glidedash (20 s sem quadro com o jogo na frente → `glidedash_hang.log` com a pilha + fecha o jogo; `HangWatchdog=`, no launcher em avançado) e tempo limite/detecção de janela travada no `lshot.ps1`; testado em janela (8 aberturas sem falso alarme, travamento simulado fechado em 21 s). Não testado: travamento real, tela cheia, `FullscreenAttributes = fake`. -> DETAILS "NFS2SEA em tela cheia travou o PC".

## Alterações fora dos repositórios (como desfazer)
Pasta do jogo `B:\DEV\NFSIISE 1.4.0`, limpa em 2026-11-21: na raiz só o que os 4 exes e o launcher usam; o resto em
`<jogo>\tools\` (`LEIA-ME.txt` lá): `dgvoodoo\` (zip + dgVoodooCpl), `shims-sdb\` (SDB já instalados no Windows),
`pt-br\` (instalar/desinstalar .bat + pt-br.ps1; dados em `lang\pt-br`), `originais\`, `cd-original\` (autorun, SETUP,
REDIST, UTILITY, IP.EXE, ajuda, ícones). Backups intermediários `.pre-*`/`.bak*`, logs de teste, SDL3.dll (ninguém
usa) e `Jogar 3dfx (Glide).bat` (o launcher faz igual) foram para a Lixeira.
- `NFS2SEN-GL.EXE`, `DDNGL.dll`, `DDNGL.txt`, `NFS2SEN-GL.log` (gerado a cada execução): apagar.
- `ddnfs.dll` (de `ddnfs-43`) + `DDNFS.txt`: restaurar `tools\originais\ddnfs.dll.original`.
- `SDL2.dll` 2.30.1 completo: restaurar `tools\originais\SDL2.dll.nfs2se-original`.
- `nfs2se.exe` (build `cockpit`): original em `tools\originais\nfs2se.exe.original` (zaps também: `nfs2se-gl1.exe`,
  `open_config.bat`, `clean_config.bat`). Config em `%AppData%\.nfs2se\nfs2se.conf`; backup das configs: `B:\DEV\src-zaps\backup-config-20261115-110242`.
- `Glide2x.dll` (proxy glidedash; NFS2SEA) e `Glide2x_real.dll` (dgVoodoo); `glidedash.txt`, `dgVoodoo.conf` (original em `.glidedash-bak`, recriado pelo glidedash se faltar).
- `NFS2SE Launcher.exe`, pasta `launcher\`, `cheats.txt`/`cheats.log` (gerado), `replay.rpy` (replay salvo pelo jogo).
- Idioma: `lang\pt-br`, `text.swe` + `*.original` no slot sueco (usados pelo launcher para desfazer: não apagar), `install.win` (original `tools\originais\install (2).win`), `EACSND.DLL` (original em `tools\originais`), `wsockipx.txt`/`WSOCK32.dll` (LAN).
- Os saves (`FEDATA\PC\CONFIG\config.dat`) mudam com cheats (desbloqueio permanente); os testes restauram do backup.
- Antivírus (2026-11-23): VirusTotal acusava launcher 9/71, DDNGL 10/71 (Razy = 1 motor BitDefender em 7 OEMs),
  WSOCK32 4/71 (`Mal/PWS-BJ`: formato de proxy wsock32 = ladrão de senha antigo), nfs2se 3, Glide2x 2, ddnfs 0 — tudo
  heurística/ML. Mudança: recurso de versão em WSOCK32/Glide2x/DDNGL (`version.rc` + windres nos build.ps1), `-s` no
  WSOCK32 e Glide2x (tinham tabela de símbolos no fim), launcher com `AssemblyInfo.cs`, ícone de
  `tools\cd-original\NFS2SEN.ICO` e sem `cmd.exe` (fica com afinidade 1 só no instante do Process.Start; o filho herda).
  Testado em janela: 4 exes abrem, afinidade 1 herdada. Resultado no VirusTotal: DDNGL 10→0, launcher 9→2 (Bkav,
  SecureAge; sumiu o Varist "Eldorado" que o colega viu), WSOCK32 4→3 (Cynet, Google e `Mal/PWS-BJ` da Sophos/ZoneAlarm
  continuam: é o formato de proxy wsock32; saídas: falso positivo à Sophos ou WSOCK32 opcional), Glide2x 2→1 (Cynet).
- Antivírus do instalador (2026-11-29): RecompLauncher reteve a submissão no "Virus scan"; Setup v1.1 tinha 8/66 (Defender
  `Wacatac.B!ml`). Setup v1.2 sem PowerShell/sdbinst e com o payload fora do exe (`NFS2SE-data.dat`): 2/66. Detalhes no
  README do `NFS2Installer` (seção Antivírus). Zip v1.2 ainda 4/66, um deles o `WSOCK32.dll` (`Mal/PWS-BJ`).
  Release v1.2 publicada no fork (zip com Setup/Update/.dat + zip de arquivos prontos); falta o usuário reenviar no RecompLauncher.

## Próximos passos possíveis
- Investigar o retângulo do split screen (comparar com `NFS2_SOFTWARE_3D=1`) e testar split/DetailLevel 1-2.
- Refazer o céu Glide (recortar segmentos; achar o atraso de matriz); levar o buffer 640x70 ao GL.
- Céu/painel em alta resolução; iluminação por polígono; acelerador parcial; testar LAN e controle físico.
- Confirmar visualmente SLIP/CHASE/ROADRAGE/RUSHHOUR e a chuva nas pistas ainda não vistas.

## Onde está cada coisa
- Repos locais (só `nfs-recompiled` tem remoto, o fork no GitHub; nada é enviado sem o usuário): `B:\DEV\src-zaps\NFSIISEN-GL` (este), `ddnfs-43`, `NFSIISE` (branch `cockpit`; BrakeGlow feaaf1f), `NFS2Launcher`, `NFS2Lang`, `B:\DEV\nfs-recompiled` (glidedash = proxy do NFS2SEA: dash, LOD, aspecto, cheats; `PORTING_NOTES.md` antigo).
- Build: `. B:\DEV\buildenv.ps1`; `.\build.ps1` aqui (`-NoInstall` só compila; log `build\build.log`); `ddnfs-43\build.ps1` (copiar à mão); launcher `build.ps1`; capturas do launcher `shots.ps1`.
- Documentos: `CLAUDE.md` (regras), `ADDRESSES.md` (endereços do exe), `DETAILS.md` (técnico por tema), `HISTORY.md` (diário), `build\fkeys_notes.md`, `README-final-fkeys.md`.
- Ferramentas (`tools\`): `drive.ps1`, `fktest.ps1`, `fps.ps1`, `blackcount.ps1`, `race.ps1`, `shotfull.ps1`, `vpad\` (controle virtual: `vpad.exe cmd.txt` antes do jogo, `pad.ps1`; RT acelera, LT freia), `litmask.cs`, `peak.exe`.
- Capturas: `shots\` (neste repo), `B:\DEV\src-zaps\cheats-test-shots` (cheats e chuva).
- Diagnósticos por variável de ambiente: lista em DETAILS "Linhas retas" (`NFS2_GL_*`, `NFS2_HP_NOQUAD`, `NFS2_VIEWLOG`); `NFS_DASH`, `NFS_BRAKELOG` (3dfx).
- Instalador `NFS2SE Setup.exe` (repo `B:\DEV\src-zaps\NFS2Installer`, 2026-11-26): pede CD/ISO/pasta + zips do zaps166, embute só nossos arquivos e patches; testado da ISO (1694 arquivos conferidos). Refazer após mudar qualquer binário: `build.ps1 -Cd <CD montado>`.
