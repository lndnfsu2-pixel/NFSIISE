# Detalhes técnicos por tema

Conteúdo integral do antigo PORTING_NOTES.md (movido em 2026-11-21). Status curto: `PORTING_NOTES.md`.

## Índice
- Os três executáveis (pasta `B:\DEV\NFSIISE 1.4.0`)
- Funciona (testado na RTX 5070 Ti, 3840x2160)
- Distância de desenho e LOD dos carros (níveis iguais nas 4 versões, 2026-11-17)
- Quebrado / limitações
- Alterações fora deste repositório (como desfazer)
- Próximos passos possíveis
- Widescreen "Hor+" no nfs2se.exe (2026-11-17; repo `B:\DEV\src-zaps\NFSIISE`, branch `cockpit`, commits 9862118 / asm e5885f7)
- Widescreen "Hor+" no NFS2SEN.EXE e NFS2SEN-GL.EXE (2026-11-17; `src\horplus.c`)
- Linhas retas, fumaça e bordas no NFS2SEN-GL (2026-11-17; `src\glpoly.c`, `src\glrender.c`)
- Emendas da faixa de pedestres (2026-11-17, polimento)
- Modo janela no NFS2SEN.EXE e NFS2SEN-GL.EXE (2026-11-17; `src\winmode.c/.h`, compartilhado com `ddnfs-43`)
- Launcher (2026-11-17; repo `B:\DEV\src-zaps\NFS2Launcher`)
- Teclas de função na corrida (2026-11-17; `src\brightness.c`, notas em `build\fkeys_notes.md`)
- Corte lateral do cenário, filtro de distância e buffer 640x70 (2026-11-20)
- Frestas/zigue-zague na pista distante e furos nos carros da IA (2026-11-20, `src\glpoly.c`)
- Bandeirolas, contornos, lanternas e céu Glide (2026-11-20)
- Luz de freio com brilho no nfs2se.exe (2026-11-20; repo `B:\DEV\src-zaps\NFSIISE`, `src\Glide2x\BrakeGlow.c`)
- Cockpit: F355, Nazca C2, Mustang (2026-11-20, `src\Glide2x\Cockpit.c`)
- Cheats (cheats.txt) (2026-11-21; `src\cheats.c/.h`, compartilhado pelas 4 versões)
- Chuva (cheat RAIN) no NFS2SEN-GL (2026-11-21; sem mudança de código)
- Chuva nas versões 3dfx (nfs2se.exe e NFS2SEA.EXE) e cheat RAIN (2026-11-21; `src\cheats.c`)
- Resolução da tela cheia `FullScreenSize` (2026-11-21; 3 versões + launcher)
- Filtro de texturas (AF), ampliação xBR e nitidez CAS (2026-11-21; nfs2se.exe, NFS2SEN-GL, launcher)
- Contorno escuro em postes/árvores e lanternas da IA sumindo (2026-11-21; `src\ddraw_gl.c` present)
- Carros da IA piscando: painel/lanternas aos pedaços e buracos com o asfalto (2026-11-21)
- Trânsito em todos os modos `TRAFFIC=` (2026-11-22; `src/cheats.c`, 4 versões + launcher)

---

## Status antigo (2026-11-17)

## Os três executáveis (pasta `B:\DEV\NFSIISE 1.4.0`)
| Exe | Vídeo | Aspecto | Estado |
|---|---|---|---|
| `NFS2SEN-GL.EXE` (abre direto; afinidade 1 núcleo no DllMain do DDNGL.dll) | 3D na GPU (OpenGL) + 2D do jogo por cima | Hor+ 16:9 (`DDNGL.txt` `AspectRatio`) | funciona, ~64 fps |
| `NFS2SEN.EXE` | software, apresentado pelo `ddnfs.dll` (SDL_Renderer) | Hor+ 16:9 (`DDNFS.txt` `AspectRatio`) | funciona, sem pisca, 64 fps |
| `nfs2se.exe` (zaps, Glide→OpenGL, compilado com cockpit) | GPU | Hor+ 16:9 (`nfs2se.conf`) | funciona, painel na câmera 1 |

## Funciona (testado na RTX 5070 Ti, 3840x2160)
- NFS2SEN-GL: menus, corrida, perseguição, **cockpit** e **split screen** com o 3D em OpenGL
  (~980 polígonos/quadro em uma tela, ~1100 em split, 0 por software); 64 fps (limite do jogo).
- Controle de Xbox (virtual, via ViGEmBus) até a corrida nos três: A e analógico nos menus; acelerar RT, frear LT,
  direção no analógico esquerdo, botões. Mapeado no menu do jogo para NFS2SEN/NFS2SEN-GL (one player e split).
- Som nos três (sessão de áudio ativa). Mouse dos menus ok em 4:3 (o cursor do jogo é relativo, DirectInput).
- Fallback: `NFS2_SOFTWARE_3D=1` (3D por software, ~19 fps).

## Distância de desenho e LOD dos carros (níveis iguais nas 4 versões, 2026-11-17)
- Os limites são constantes no código; as opções "car detail"/"view distance" do jogo só reduzem a partir delas.
  Originais: modelo alto do carro até 15 m no SEN (25 m no SEA/nfs2se.exe), médio até 40 m, carro some a 200 m;
  pista: raio de blocos 500 m, corte 500 m, detalhe alto até 110 m, médio até 150 m, 2000 polígonos/quadro;
  split screen 400/440/60/92 m e 700 polígonos (+B8=24); retrovisor 150/100/40/80 m, 250 polígonos.
- **`DetailLevel=0..3`** (padrão 3; `HighDetail=0|1` antigo = 1|3) em `DDNFS.txt`, `DDNGL.txt`, `glidedash.txt` e
  `nfs2se.conf`. Tabela (corte/raio/alto/médio m, polígonos, carro alto m, carro split m), igual nos 4 códigos:
  0 baixo 350/350/60/90, 1200, 10/7,5 · 1 médio = original 3dfx 500/500/110/150, 2000, 25/18,75 ·
  2 alto 750/750/300/450, 4000, 60/45 · 3 máximo 1000×4, 8000, 200/150 (= cortes do carro, 200 m).
  Split screen usa sempre os valores de um jogador (init casos 1-2 e o ramo split da opção view distance) - correção
  do zaps no nfs2se.exe estendida aos outros. Retrovisor fica original em todos.
- Onde: `src\detail.c/.h` (DDNGL.dll e ddnfs.dll - o `ddnfs-43\build.ps1` compila pelo caminho; VAs 0x45A004/0x45A0F0
  carro, 0x434F6B..0x435013 opção, 0x435522..0x4355C5 init); `nfs-recompiled\glidedash\lod.c` (RVAs 0x6AD55/75,
  0x44AEB..0x44B93, 0x450A2..0x45145); nfs2se: `Wrapper.c` `setDetailLevel` → globais `lodTrack*`/`lodCar*` lidos pelo asm
  (`sub_4465C0` também no ramo split). Todos conferem os bytes originais antes de gravar.
- Bug do recompilado nfs2se corrigido: retrovisor +B0 era o endereço de `dword_500000` (272 m) em vez de 0x500000 = 80 m.
- Testado (2026-11-17): corrida de um jogador em nível 3 nos 4 (logs do DDNGL/glidedash; NFS2SEN demora a carregar mas
  roda); nfs2se em nível 0 (memória confirma 350/350/60/90). **Split screen e níveis 1-2 não testados em jogo.**
  Backups: `nfs2se.exe.pre-highdetail`, `ddnfs.dll.pre-detail`.
- A pista só desenha blocos que estão na lista de visibilidade do arquivo da pista (limite do jogo): acima de ~1000 m não
  ganha nada; > ~2896 m estoura o quadrado. Polígonos > 8000 não testados (buffer cheio = buracos).

## Quebrado / limitações
- Split screen (NFS2SEN-GL): após trocar a câmera do player two apareceu um retângulo com imagem antiga acima do
  quadro RECORD da metade de baixo (~0..85 x 400..443). Não é polígono; não comparado com o modo software.
- Céu, painel, HUD e retrovisores em 640x480; iluminação por polígono ignorada.
- Acelerador parcial (gatilho 35 %) quase não move o carro (nos três). Após F11 no nfs2se.exe o carro não acelerou
  em 4 s. Não investigados.
- Game type (one player/split) volta para one player ao reabrir o jogo.
- `tools\race.ps1` acha o RACE com imagem esticada ou 16:9; com barras use `-Aspect 1.333` (4:3) ou `-Aspect 2.333` (21:9).
- Em tela cheia o nfs2se.exe não deixa capturar a tela (fica congelada); Alt+Enter para janela.
- Não testado: LAN entre dois PCs e controle físico (código de rede/entrada do exe intocado).

## Alterações fora deste repositório (como desfazer)
- `NFS2SEN-GL.EXE`, `DDNGL.dll`, `DDNGL.txt`, `NFS2SEN-GL.log`: apagar.
- `ddnfs.dll` (versão 4:3/Hor+ de `B:\DEV\src-zaps\ddnfs-43`) + `DDNFS.txt`: apagar e renomear `ddnfs.dll.original`.
- `SDL2.dll` 2.30.1 completo: apagar e renomear `SDL2.dll.nfs2se-original`.
- `nfs2se.conf`: `KeepAspectRatio` 0→1. Backup das configs: `B:\DEV\src-zaps\backup-config-20261115-110242`.

## Próximos passos possíveis
- Investigar o retângulo do split screen (comparar com `NFS2_SOFTWARE_3D=1`).
- Céu/painel em alta resolução; iluminação por polígono.

## Widescreen "Hor+" no nfs2se.exe (2026-11-17; repo `B:\DEV\src-zaps\NFSIISE`, branch `cockpit`, commits 9862118 / asm e5885f7)
- **Como usar**: `%AppData%\.nfs2se\nfs2se.conf` → `AspectRatio=16:9` (16:10, 21:9, 1.78...; `4:3` ou vazio = original e
  aí vale `KeepAspectRatio`). Está em **16:9** (monitor do usuário). 21:9 no monitor 16:9 = barras em cima/embaixo.
  Cena 3D com mais visão dos lados e sem distorção; painel do cockpit, HUD e menus esticados (aceito).
- **Fórmula**: o jogo projeta `sx = x*focalX/z + 320` (float `dword_4D5294`, setup em `sub_433910` a partir do FOV de
  `sub_4808D0`: 90° → focalX = 320). Hor+: `focalX *= k`, `k = (4/3)/aspecto` (`aspectScaleX` float e `aspectScaleXFixed`
  16.16 em `src/Wrapper.c`; 16:9 → 0,75, 21:9 → 0,5714). Também na câmera com zoom (`loc_44DD72`).
- **Corte nas laterais** (senão some pista/carro na borda nova): blocos da pista em `sub_447870` (4 cantos em espaço de
  câmera: some se todos `x > z` ou todos `-x > z`, cone fixo de 90°) → compara `k*x` (helper `aspectScaleEax` no asm);
  carros em `sub_46C820` (`|x|/2 > profundidade`) → `k*|x|/2`. Objetos do cenário só têm corte por distância
  (`sub_470E70`); o céu é cúpula 3D (`sub_42CFB0`) e sai certo. Endereços equivalentes no NFS2SEA.EXE e padrões de bytes:
  `B:\DEV\nfs-recompiled\PORTING_NOTES.md` (seção widescreen). **Para o NFS2SEN.EXE (software)**: procurar o mesmo
  `sub_433910`/`sub_4A05C8`; no software o rasterizador provavelmente usa o focal em ponto fixo `dword_4DAC24`
  (`= (w/2)·cos/sin`, `sub_4A05C8`), que também precisaria de ×k, além dos dois cortes acima.
- **Imagem**: `OpenGL2.c` cria o framebuffer já na proporção escolhida (ex. 3840x2160) com escala X ≠ Y em
  `setClipWindow`, e o `grBufferSwap` centraliza com barras pretas.
- **Testado** (janela 1280x720, depois instalado; 64 fps): 4:3 idêntico ao de antes (barras laterais), 16:9 preenche,
  21:9 com barras; carro com as mesmas proporções em todos, mais cenário nos lados; câmeras perto/longe/cockpit (painel e
  horizonte alinhados), retrovisor, céu; **split screen** em 16:9 ok. Capturas em `shots\`: `ws43_start`, `ws_r1full`
  (16:9), `ws219_start`, `ws219_cock2`, `ws_c1` (cockpit 16:9), `bur219_*` (dirigindo 21:9), `ws_split`.
- Não verificado: carro adversário entrando pela borda lateral (larguei em último); tela cheia não capturável (testes em
  janela, `StartInFullScreen=1` restaurado). Backup do exe anterior: `nfs2se.exe.cockpit-bak`.

## Widescreen "Hor+" no NFS2SEN.EXE e NFS2SEN-GL.EXE (2026-11-17; `src\horplus.c`)
- **Como usar**: `DDNGL.txt` (NFS2SEN-GL.EXE) e `DDNFS.txt` (NFS2SEN.EXE) → `AspectRatio=16:9` (16:10, 21:9, 1.78...;
  `4:3` ou sem a linha = original, e aí vale `KeepAspectRatio`). Os dois estão em **16:9** (monitor do usuário).
  O jogo é remendado na memória ao abrir (SetCooperativeLevel) e a imagem 640x480 é mostrada com essa proporção
  (21:9 no monitor 16:9 = barras em cima/embaixo). Cena 3D sem distorção e com mais visão dos lados; painel do cockpit,
  HUD e menus esticados (aceito).
- **Código compartilhado**: `src\horplus.c/.h` (sem CRT) entra no `DDNGL.dll` (build.ps1) e o `ddnfs-43\build.ps1` compila
  o mesmo arquivo por caminho. DDNGL: `glrDisplayAspect()` (glrender.c) decide a forma (AspectRatio / 4:3 / esticado)
  para o viewport do GL (3D e quadro de software usam o mesmo viewport → alinhados) e para o remapeamento do mouse
  (ddraw_gl.c, mesmo retângulo de `horplusFit`). ddnfs: `displayAspect()` + barras pretas só fora do retângulo.
  Log do DDNGL: linha `horplus: Hor+ aspect ...` (o ddnfs não tem log).
- **Projeção do exe de software**: tudo em ponto fixo (não há `fptan` no exe). `sx = x*focalX/z + centroX`, focalX = int
  `0x4CA478` (= `dword_4DAC24` do asm), gravado pelo setup `0x491F58` (= `sub_4A05C8`, 90° → 320) e pela câmera com zoom
  (`0x43C3E0`). Hor+: as duas gravações viram `call` de um stub que grava `round(eax*k)`, `k = (4/3)/aspecto`
  (16:9 → 0,75; 21:9 → 0,5714); o focalY sai do eax sem escala (o stub preserva eax).
- **Cortes laterais** (como no 3dfx): blocos da pista `0x4363FD` (4 cantos, passo 0x20, x +0 / z +8; teste inteiro
  trocado por `k*x > z`, saídas 0x436330 pula / 0x436463 desenha); carros `0x45A2BB` (`|x|/2 > prof.` → `k*|x|/2`).
- **Céu** (só software, também no GL: é desenhado pela lista 2D do jogo, não pela entrada de polígono): anéis de 16
  segmentos (`0x472B00..0x473160`) projetados por `0x449F10` com o z de todos os vértices trocado por uma constante
  (`[0x51B868]`, em `0x4732A0`) → x na tela = focalX·R·sen(ângulo)/zc, no máximo ~1,5·focalX do centro. Em 16:9 ainda
  cobre a tela; em 21:9 sobrava imagem velha nas laterais acima do horizonte. Com k < 0,75 o `imul [focalX]` de
  `0x449F31` vira `call` de um stub com focalX·(0,75/k) (céu igual ao de 16:9, um pouco mais largo que a cena).
- **Testado** (tela cheia 3840x2160, teclado): `NFS2SEN-GL.EXE` 16:9 (`shots\hp169_*`, `hpd_grid.png`: largada,
  dirigindo, câmeras perto/longe/cockpit com retrovisores), 21:9 (`gl219b_grid.png`), 4:3 com barras (menu
  `hp43_after.png`), original esticado para comparar (`hp43s_after.png`), split screen 16:9 (`sp_k.png`);
  `NFS2SEN.EXE` 16:9 (`sw169_grid.png`, cockpit), 21:9 (`sw219b_grid.png`), 4:3 igual ao original (`sw43_after.png`).
  **64 fps** em todos (limite do jogo; o fps.ps1 mede ~75 em 21:9 por causa das barras — artefato da medição).
- **Limitações**: nas bordas novas às vezes aparece o "chão" lilás do céu: é o fim do corredor de terreno da pista
  (com o corte de blocos desligado continua igual — a pista só tem os blocos da lista de visibilidade). O mouse do jogo
  é relativo (DirectInput): mover o cursor do Windows não move o do jogo, então o remapeamento só foi conferido no
  código. Carro adversário entrando pela borda lateral e split screen em 21:9 não verificados.

## Linhas retas, fumaça e bordas no NFS2SEN-GL (2026-11-17; `src\glpoly.c`, `src\glrender.c`)
- **Zigue-zague (faixa de pedestres, prédios, faixas da pista)**: o gancho só recebia x/y inteiros de 640x480 e o
  OpenGL mapeava a textura de forma afim por triângulo (o rasterizador do jogo também é afim, com subdivisão).
  Agora ganchos de entrada em `0x471710` (quad), `0x471390` (triângulo) e `0x472290` (quad da pista) guardam o eax;
  o gancho do polígono acha o registro de vértice de cada x/y (±1 px) e grava a projeção exata
  (`x*focalX/z + centro`, com o focal já Hor+) e w = z → textura com perspectiva correta e vértices fracionários.
  Os cantos deslocados ±1 px dos quads da pista (tapa-frestas do software) usam o canto exato
  (`NFS2_GL_EXPAND=1` volta ao deslocamento). ~99,9 % dos polígonos ficam exatos (`NFS2_GL_DIAG=1`).
  Passo extra "base": os mesmos polígonos nas posições inteiras por baixo (cobre fiapos distantes que o software
  pinta e a geometria exata não cobre). Polígonos que o software não rasterizou (traseiras, fora do clip) não
  vão ao GL, exceto fiapos com ≤2 px. `NFS2_GL_PRECISE=0` desliga tudo isso.
- **Quadrados pretos da fumaça**: a fumaça NÃO é polígono: é sprite 2D translúcido (span `0x491431`,
  dest = T[texel][dest], tabela aditiva `[0x4CC93C]`) desenhado depois do 3D. Sobre o sentinela 0xFF dava
  T[t][0xFF] = preto. O span foi substituído (`spriteTranslucent`): fora do 3D faz o mesmo que o jogo; sobre o
  sentinela acumula num overlay 640x480 (cor = dest·mul + add, cada linha de T ajustada a a·dest+b com a paleta
  atual) que o GL aplica sobre o 3D. `NFS2_GL_SMOKE=0` desliga. Achado com `NFS2_GL_WATCH=x,y` (watchpoint de
  hardware num pixel; loga quem escreve) e `NFS2_GL_NOGEOM=1` (3D magenta).
- **Sombras/marcas de pneu** (modos 2/6, texel 0xFE → dest = tabela `0x4CC83C`[dest]): antes preto 50 %; agora cada
  tabela do quadro é ajustada a a·dest+b (hoje 0,74·dest, escurece). Ordem do jogo respeitada: remap antes do teste
  0xFF/0xFE (modos 5/6).
- **Pedaços pretos nas bordas / contorno preto em árvores e postes**: pixels sentinela sem cobertura GL mostravam a
  cor de limpeza. (1) No começo de cada quadro 3D, sentinelas que sobraram do quadro anterior voltam à última cor
  real do pixel (como o software mostra: lilás/imagem antiga além do fim da pista); (2) o framebuffer GL tem alfa
  (cobertura): onde o 3D não cobriu, um passo desenha "o que está debaixo do 3D" (céu etc.). `NFS2_GL_CLEARGREEN=1`
  pinta as frestas de verde (diagnóstico). A falta de terreno nas laterais Hor+ continua (limite da pista), mas sem
  preto.
- **Testado** (3840x2160, 16:9, teclado): largada, dirigindo, freadas com fumaça, raspando muro, câmeras
  perto/longe/pára-choque/cockpit com retrovisores, **split screen**; 64 fps (draw calls ~3800/quadro por causa do
  passo base, sem efeito no fps). Capturas: `shots\fix_zebra_before_after.png`, `fix_building_before_after.png`,
  `fix_smoke_before_after_software.png` (antes / agora / software puro), `fix_edges_before_after.png`,
  `camn_*.png`, `split_*.png`.
- Diagnósticos (variáveis de ambiente): `NFS2_GL_DIAG`, `NFS2_GL_WATCH`, `NFS2_GL_SWMODE=n` (modo n por software),
  `NFS2_GL_NOGEOM`, `NFS2_GL_CLEARGREEN`, `NFS2_GL_AFFINE`, `NFS2_GL_EXPAND`, `NFS2_GL_PRECISE`, `NFS2_GL_SMOKE`.
- Pendências: modo 7 (polígono translúcido) continua aditivo aproximado (não apareceu nesta pista); textura ainda sem
  mipmap (serrilhado em textura distante); o buffer pequeno 150x70 (~430 polígonos/quadro por software) não foi
  investigado; outras pistas não testadas.

## Emendas da faixa de pedestres (2026-11-17, polimento)
- Restavam pequenos saltos das listras nas emendas dos quads da pista. Causas (no mapeamento de textura, não em
  frestas: sem o passo base e com `NFS2_GL_CLEARGREEN=1` não aparece verde ali):
  1. os quads da pista (`0x472290`) dão cada canto 2 vezes com a textura recuada meio texel (+0x8000); com os cantos
     exatos as duas cópias caíam no mesmo ponto com coordenadas diferentes → meio texel de salto nas emendas e
     diagonais. Agora vértices seguidos do mesmo registro viram um só, com a coordenada "de fora" do par
     (`mergeCornerPairs`);
  2. o jogo mapeia uma textura inteira como 0..tamanho-1 (`sar 16; dec; shl 16`): a última linha/coluna só encosta
     na borda e o próximo quad começa um texel antes. Polígonos com faixa exatamente 0..tamanho-1 passam a 0..tamanho
     (`stretchFullTexture`; ~95 % dos polígonos);
  3. o filtro bilinear (GL_REPEAT) pegava texels da borda oposta da textura na emenda: os 4 texels agora ficam dentro
     da faixa de texels do próprio polígono (atributo `aC` no shader).
- Captura (mesmo ponto da largada, antes/depois, geral e zoom 1:1): `shots\fix_seams_before_after.png`
  (+ `fix_seams_before_full.png` / `fix_seams_after_full.png`); `fix_zebra_before_after.png` refeita com a versão
  atual. O que sobra numa emenda é só a mudança do desenho/iluminação da textura de um segmento para o outro (igual
  no modo software). Cockpit, fumaça e split screen conferidos de novo; 64 fps.
- Diagnóstico novo: `NFS2_GL_NOBASE=1` (sem o passo base); `NFS2_GL_DIAG` loga a faixa uv dos primeiros polígonos.

## Modo janela no NFS2SEN.EXE e NFS2SEN-GL.EXE (2026-11-17; `src\winmode.c/.h`, compartilhado com `ddnfs-43`)
- **Chaves** (em `DDNFS.txt` e `DDNGL.txt`, no começo da linha; `#` = comentário):
  `Windowed=0|1` (0 ou ausente = tela cheia, como antes) e `WindowSize=LARGURAxALTURA` (área cliente, ex. `1280x960`;
  vazio = 2/3 da altura do monitor, largura pelo aspecto escolhido: `AspectRatio`, senão 4:3 com `KeepAspectRatio=1`, senão aspecto do monitor).
- **Como funciona**: em `SetCooperativeLevel`, antes de `SDL_CreateWindowFrom`, a janela do jogo vira `WS_OVERLAPPEDWINDOW`
  (redimensionável, sem topmost), tamanho pedido, centralizada na área de trabalho do monitor. `winProc` (subclasse) impede
  que o exe volte o estilo/topmost e usa `DefWindowProc` para o não-cliente (o exe pintava a moldura de preto, sem legenda).
  O filho GL do DDNGL segue a área cliente também em `WM_SIZE` (antes só a cada 64 quadros). A imagem mantém o aspecto
  (barras pretas dentro da área cliente) e o mouse usa o retângulo cliente. Tela cheia: nada muda (filho GL 1 linha menor).
- **Testado** (3840x2160): `1280x960` e vazio (2560x1440 em 16:9) nos dois exes; menus ok, corrida no GL a 64 fps, redimensionar
  pela borda/`SetWindowPos` ok; `Windowed=0` volta a 3840x2160 estilo popup. O exe não reposicionou a janela sozinho.
- Capturas para o launcher: `shots\launcher\win_sw.png` e `win_gl.png`. Backup do `ddnfs.dll` anterior na pasta do jogo: `ddnfs.dll.pre-window`.
- Observação: com `AspectRatio=16:9` numa janela 4:3 (1280x960) a imagem fica com barras em cima/embaixo; use `WindowSize=1280x720` p/ 16:9.

## Launcher (2026-11-17; repo `B:\DEV\src-zaps\NFS2Launcher`)
- `NFS2SE Launcher.exe` na pasta do jogo: escolhe NFS2SEN / NFS2SEN-GL / NFS2SEA / nfs2se.exe e edita DDNFS.txt,
  DDNGL.txt, glidedash.txt, dgVoodoo.conf, nfs2se.conf, wsockipx.txt e install.win (idioma). Capturas em
  `<jogo>\launcher\shots` (geradas por `shots.ps1` a partir de `shots\` e `shots\launcher\`). Build: `build.ps1`.
- Prints (2026-11-22): `tools\lshot.ps1` (uma corrida, janela; captura dupshot → PrintWindow → CopyFromScreen; sem
  tecla na intro; câmera do nfs2se.exe = 3× RB no vpad), `tools\lshot_batch.ps1` (um job por valor; base 16:9, detalhe 3,
  filtro 16x, nitidez 0, carro 25 m; para o lote em qualquer falha; nunca NFS2SEA nem tela cheia sem o usuário),
  `deskblur.ps1` (janela nítida, área de trabalho desfocada), `pick.ps1` (rajada → quadro mais parecido com a base).
  Save com Mystic Peaks + McLaren: `shots\lshot2\_state\config_mystic_mclaren.dat` (lshot copia antes de cada corrida).
  **NFS2SEA em tela cheia travou o PC em 2026-11-22** (tela preta, nem finalizar tarefa; reset pelo botão).

## Teclas de função na corrida (2026-11-17; `src\brightness.c`, notas em `build\fkeys_notes.md`)
- Mesmo mecanismo e mesmas teclas padrão no 3dfx (nfs2se.exe/NFS2SEA) e no software (NFS2SEN/NFS2SEN-GL); despachante
  do software em `0x45EC75..0x45ED42` (`mov eax,<bit>; mov edx,edi; call 0x44A0E0; jz; call handler`).
- Iguais nos dois: F3 distância, F4 horizonte, F5/F6 HUD/mapa (3 estados), F8 música, F9 efeitos, F11/F12 reset.
  F7 retrovisor existe no software, mas só na câmera cockpit em painéis que têm espelho.
- Diferentes por natureza do exe de software (mantidas): F1 = tamanho da tela 3D (o exe de software não tem
  código nem dados de chuva), F2 = divisor da resolução 3D (no 3dfx é detalhe do carro; no GL quase não muda nada).
- **F10 brilho** faltava no software (tecla ligada ao bit 9 mas sem leitor; e F10 chega como WM_SYSKEYDOWN, que o
  exe nem vê). Agora: a chamada do teste do F9 (`0x45ED34`) vai para um stub que lê F10 com GetAsyncKeyState (só
  ao apertar, com a janela do jogo em foco) e depois segue para o teste original. Passos iguais ao 3dfx: gama
  1,0..2,3 de 0,1 em 0,1, dá a volta; Shift+F10 desce. Começa em 1,0 (visual original). Aplicado na paleta:
  DDNGL (`glrPresent8`, vale para 3D, quadro e overlays) e ddnfs (conversão paleta→RGB no Unlock). Não grava.
  Testado: NFS2SEN-GL (log `brightness: gamma 1.1..1.5`) e NFS2SEN (capturas `shots\br_cmp.png`, `brs_cmp.png`).
  Não testado: Shift+F10, menus 16 bpp (o brilho não se aplica a eles), NFS2SEA+dgVoodoo.
  Backup: `ddnfs.dll.pre-brightness`. Teste de teclas: `tools\fktest.ps1 -Exe <exe> -Tag <t>`.

## Corte lateral do cenário, filtro de distância e buffer 640x70 (2026-11-20)
- **Corte por quad em 0x436BA0** (o que ainda cortava pista/terreno/prédios nas bordas Hor+): o montador da lista de
  desenho (via ponteiro `[0x4DEAE8]`, tabela de LOD `0x4C515C`; chamado pelo laço de blocos `0x4366A2`/`0x43676E` e pelo
  desenho de objetos `0x435D10` → `0x435F9F`) pula o quad se os 4 vértices têm `x > z` ou `-x > z` (cone fixo de 90°,
  `0x436C01..0x436C7E`; pula → `0x436C26`, mantém → `0x436C7F`). O 3dfx (`sub_448270`) usa outcodes de tela, por isso
  não precisou. Agora `jmp hpQuadStub` em `0x436C01` com `k*x > z` (`horplus.c`, confere os bytes; vale no DDNGL.dll e no
  ddnfs.dll). Log: `horplus: ... quad 1`. Diagnóstico: `NFS2_HP_NOQUAD=1` (corte antigo).
  Testado no NFS2SEN-GL 16:9: barranco/terreno da esquerda vão até a borda (`shots\fix_sidecull_before_after.png`);
  ~2100-2600 polígonos GL/quadro em DetailLevel 3, 64 fps. A faixa clara à direita (água/fim do terreno) aparece igual
  nos dois. **NFS2SEN.EXE (ddnfs.dll novo instalado, backup `ddnfs.dll.pre-quad`) não testado em jogo.**
- **Filtro de distância ("mipmap")**: texturas são índices de paleta (sem mipmap de hardware); o shader (`kFSPoly`,
  `uLinear = 2`) mede a área do pixel em texels (dFdx/dFdy) e, quando > 1 texel, tira a média de até 4x4 amostras já
  convertidas pela paleta/remap/transparência. `NFS2_GL_MIP=0` desliga. Efeito sutil em 4K (asfalto/grama/janelas
  distantes menos granulados, `shots\fix_mip_before_after.png`: em cima sem, embaixo com); 64 fps.
- **Buffer pequeno**: `NFS2_VIEWLOG=1` agora loga o tamanho do alvo (descritor `0x4CA6BC`: +4 largura, +8 altura).
  É uma superfície 640x70 com recorte 0,0-150,70 (base diferente da vista principal), ~440 polígonos/quadro por
  software, desenhada **também na câmera de fora** sem aparecer na tela capturada. Provável retrovisor (câmera própria
  150/100/40/80 m, 250 polígonos). Ainda não achado onde é copiado para o quadro (usar `NFS2_GL_WATCH` num pixel do
  espelho no cockpit). Seletor do alvo de desenho: `0x477F2C` (copia 14 dwords p/ `0x4CA6BC`); clip `0x4788B0`.
  Levá-lo ao GL = FBO próprio + achar o blit; ganho visual pequeno.

## Frestas/zigue-zague na pista distante e furos nos carros da IA (2026-11-20, `src\glpoly.c`)
- **Causa**: `preciseVertices` ligava cada vértice inteiro da tela ao registro mais próximo (±1 px). Em polígonos
  distantes (pista no meio da tela, carros da IA longe) vários registros caem no mesmo pixel de 640x480 e dois cantos
  ganhavam o mesmo registro → o quad virava uma linha → frestas horizontais finas no asfalto e furos nos carros
  (com `NFS2_GL_NOBASE=1` aparecia o céu roxo; com a passada base, as frestas eram tapadas em degraus de 640x480 = o
  "zigue-zague").
- **Correção** (`assignRecords`): correspondência um-para-um vértice→registro: permutações dos registros (n == count),
  pares de cantos dos quads da pista (count == 2n, offset 0/1), triângulo de item quad (3 de 4); menor distância total,
  empate → sentido de frente (sinal da área exata aprendido dos polígonos que o jogo desenha: ~95 % positivos, votos em
  `s_frontVotes`), depois a primeira (rotações primeiro). Outras formas (polígonos recortados) = regra antiga.
  Resultado no log `NFS2_GL_DIAG`: "integer 0" (100 % exatos); "not rasterized" caiu de ~21 mil para ~9 mil / 5 s.
- Também: polígonos que o rasterizador pulou mas que, com a geometria exata, estão de frente e dentro do recorte agora
  vão ao GL (`keepUnrasterized`; ~2600/5 s; `NFS2_GL_KEEPTHIN=0` desliga). Log `diag: unrasterized kept ...`.
- Testado (largada 16:9, 4K): sem passada base não sobra fresta; com ela (padrão) a borda do asfalto distante e os
  carros ficam limpos (`shots\fix_distant_cracks_before_after.png`: em cima antes, embaixo depois); 64 fps.
  A faixa escura que atravessa o asfalto é emenda de iluminação entre segmentos (igual no software).

## Bandeirolas, contornos, lanternas e céu Glide (2026-11-20)
- **Bandeirolas ocas (Mystic Peaks)**: os polígonos transparentes dos itens (0x4718ee/0x4714ab..., não os quads da
  pista) usam agora mapeamento afim como o software (`w = 1`): a fileira de bandeiras é um quad comprido rua adentro
  com as bandeiras repetidas na textura, e com perspectiva a parte transparente caía fora da máscara de sentinelas do
  software. Um limite por razão de profundidade (z max/min > 1,3) foi tentado e deixou as bandeiras ocas: descartado.
  Testado na Mystic Peaks (largada, sem céu Glide): bandeiras inteiras e lanternas redondas
  (`shots\fix_flags_before_after.png`).
- **Contorno escuro/claro em objetos transparentes**: `keepUnder` (glpoly.c) guarda em `g_background` a cor que o
  sentinela sobrescreve (o céu deste quadro), em vez da "última cor real" velha.
- **Hash de textura completo** (era 256 amostras): texturas animadas mudavam fora das amostras.
- **Lanternas em leque com o céu Glide**: o envio da textura de nuvens deixava `GL_UNPACK_ALIGNMENT` em 4; as
  texturas do jogo têm largura ímpar e precisam de 1 (corrigido; qualquer upload novo deve deixar 1).
- **Céu Glide — PROTÓTIPO REPROVADO, fica para uma próxima tentativa** (`src\glsky.c`, desenho em
  `glrender.c drawSky`; só com `DDNGL.txt GlideSky=1` ou `NFS2_GL_SKY=1`; **desligado**, sem a opção no `DDNGL.txt`
  nem no launcher). O usuário não aprovou (2026-11-20) por dois defeitos a resolver antes de mostrar de novo:
  1. **montanhas somem às vezes**: um segmento é descartado quando uma ponta tem z < R/4 (regra do 3dfx), mas em
     16:9 parte dele ainda aparece → buraco na lateral. Recortar o segmento em vez de descartá-lo;
  2. **montanhas "andam com o carro"** (no 3dfx e no software ficam paradas, só giram): suspeita de a matriz lida na
     entrada de `0x472A70` não ser a do quadro 3D desenhado (atraso de um quadro) ou de o balanço/arfagem da câmera
     entrar na projeção plana; comparar com o horizonte do software quadro a quadro (as tiras 2D do software NÃO
     passam pela entrada de polígono 0x49291C, então a calibração por ali não funcionou).
  Detalhes da implementação: Lê `SE\3TRxx.HRZ` (27 valores), `SE\SKY.FSH`
  `CLD<pista>` (RGB565) e `SE\TRxx0.QFS` 0000-0007 (horizonte 3dfx 128x128 RGB565, verde 0x07C0 = transparente;
  QFS = refpack + FSH). Gancho na entrada de `0x472A70` (vista principal `0x4E0B5C`): matriz `view+0x44` (16.16,
  `out_j = sum v_i m[3i+j]`, igual a `0x48F378`). **Foco/centro/recorte não valem nesse momento** (ainda são os do
  retrovisor 150x70): vêm dos polígonos da vista principal (`recordPolygon`). Céu chapado e terra do software viram
  sentinela (`0x4734D8` `89 C1`→`B1 FF`, `0x473500` `89 C2`→`B2 FF`); as 8 texturas de horizonte do software (registros
  de 12 bytes em `0x51B790[k]`, campo com shape 0x7B) são apagadas (0xFF). GL desenha: cor do topo, 16 segmentos
  terra/degradê (projeção plana na distância do HRZ, segmento cai se uma ponta tem z < R/4), cúpula 13x12 aditiva
  (pistas 2-7; 7 = metade), faixa de montanhas. Restauração de sentinelas velhas passa para o gancho do céu.
  Testado na Mystic Peaks (pista 7) em 16:9: `shots\sky_glide_prototype.png`. Não testado: outras pistas, cockpit
  (retrovisor de software usa o céu sentinela), split screen, névoa (não feita).
- **Testes**: a pista não fica salva entre aberturas (nem saindo pelo menu); no menu principal, "local" + setas troca
  a pista (a 1ª seta às vezes se perde; confira o ícone). Saída pelo pause: SAIR DO JOGO → SIM.

## Luz de freio com brilho no nfs2se.exe (2026-11-20; repo `B:\DEV\src-zaps\NFSIISE`, `src\Glide2x\BrakeGlow.c`)
- **Só no nfs2se.exe** (Glide→OpenGL do zaps). `nfs2se.conf` `BrakeGlow=0` original, `1` lâmpada, `2` lâmpada + halo
  (padrão); linha "brilho da luz de freio" no launcher (vídeo, só Glide OpenGL). NFS2SEA/dgVoodoo não mudou.
- **Como o jogo faz**: ao frear troca a textura da lanterna inteira (não reenvia nada; as texturas vão todas no
  carregamento). Nos carros (`gamedata\carmodel\pc\*.qfs`, FSH) `l0NN` = lanterna apagada, `l1NN` = acesa. O jogo
  reamostra para 32x32 8 bits e envia sem nome (registro de textura = GrTexInfo + endereço, sem nome).
- **Identificação**: no 1º `grTexDownloadMipMap` o wrapper lê todos os `.qfs` de carro, guarda as `l0NN`/`l1NN` e
  compara cada textura P_8 baixada (8..128) por índice de paleta (amostra 16x16, vizinhança 3x3), **só nos texels
  opacos da imagem** (verde puro = fundo transparente; sem isso texturas de lataria quase todas verdes "casavam" com a
  lanterna e a carroceria inteira acendia: F50, F355, Indigo, Mustang). Empate (acesa ≈ apagada, 112i/Isdera) é
  decidido pela comparação exata. Melhor = `l1NN` com nota ≥ 850 (a `l101` 95x66 do McLaren reduzida a 32x32 só dá
  ~880) e ≥ 400 nos texels de lâmpada. `g_bgLit[endereço]` = índice da imagem + 1. Diagnóstico: env
  `NFS_BRAKELOG=arquivo` (texturas achadas e quantos texels de lâmpada).
- **Só o que acende** (`bgLampMask`, ao ler cada carro): texel da `l1NN` vermelho forte (r ≥ 200, máx(g,b) ≤ 0,42·r)
  E mais claro (luma +12) que o mesmo ponto da `l0NN` (escalada, média 3x3; os pares têm tamanhos diferentes). Se
  isso der < 1/4 da área vermelha forte (acesa quase igual à apagada: F355, Isdera, Mustang), vale o vermelho forte.
  Ilhas < 1/8 da maior e < 16 texels são descartadas (`bgDropIslands`: 4 pixels na seta laranja do McLaren). Prévia
  fora do jogo: `tools/litmask.cs` (mesmas regras; `litmask <pasta com subpastas de PNGs exportados por fsh.exe> <saida.png>`). O Cala dá os dois círculos; o Mustang sai em partes.
- **Efeito** (2ª redução a pedido, 2026-11-20): ao aplicar a paleta (`bgConverted`, antes do upload) os texels de
  lâmpada recebem alfa 254; o shader usa isso (`lamp = (1-a)*255`): 50 % da cor da própria textura (×0,95) no
  lugar da sombra de vértice, 30 % menos neblina. Halo: áreas de lâmpada conexas (até 4 por textura) posicionadas
  pelo triângulo que contém o centro (baricêntricas UV→tela), raio 3,2 × raio da área × escala + 2 px, queda a², alfa
  170 × neblina (o usuário achou o halo de alfa 75 / raio 2,2 / queda a³ quase sumido),
  z 8 % mais perto, sem escrita de profundidade.
  3ª rodada (2026-11-22, usuário: "corte muito reto"): raio 2,5 × raio da área × escala + 1,5 px; textura gaussiana
  (exp(-5r²), zerada na borda) × (1-r²)², cor degradê (centro = cor do vértice, borda mais vermelha: G/B da textura
  255→110); z 18 % mais perto (lataria/chão cortavam em linha reta). Backup `nfs2se.exe.pre-halo`. Testado (McLaren, freando parado e
  andando): halo redondo e suave, sem borda reta. Captura: o dupshot/shotfull deram tela preta nesta corrida; a
  captura do computer-use (app `nfs2se.exe`) funcionou, e Esc na corrida abre a pausa (START do vpad não).
- **Testado**: McLaren aprovado pelo usuário (antes de tirar as ilhas). Depois da 2ª rodada só o log e as prévias
  das máscaras; a frenagem na tela não (o jogo não pegou o controle virtual nesta sessão; um controle físico pode
  estar como jogador 1).

## Cockpit: F355, Nazca C2, Mustang (2026-11-20, `src\Glide2x\Cockpit.c`)
- Ordem dos carros (modelo 0..11 = `dshNN`): McLaren, F50, F355, GT90, Indigo, Mustang, XJ220, Lotus GT1, Esprit,
  Nazca, Cala, Isdera (tabela `aMcf1_0` no asm). Carros ≥ 12 (bônus) não têm painel no 3dfx.
- **F355 (dsh02) e Nazca (dsh09) sem painel**: esses `.qfs` (e `dsh02mph`) usam a compressão Huffman da EA (`30 FB`),
  não RefPack. `cockpitUnpack` chama o descompressor do próprio jogo `sub_49E8F0` (Watcom: eax = origem, edx =
  destino; `global sub_49E8F0` no asm). Testado: os dois painéis aparecem.
- **Mustang (dsh05) interior verde**: verde puro (R = B = 0) é a cor que o software pinta com a cor do carro (também o
  capô do Lotus GT1 em `dsh07hd.fsh`, ainda não desenhado). Não sabemos a cor do carro no 3dfx: vira cinza
  (verde × 0,28) com o mesmo sombreado. Testado.
- **Cor do carro (2026-11-20, noite)**: NFS2SEN 0x465B1A chama 0x46D520 → 0x446A90 (= asm `sub_458430`) com o índice de
  cor `[0x4DF59C + 0x40*jogador]` (asm: `dword_512270 + 0x40*dword_51220C + 0xC`) só no dsh05 e no `dsh07hd.fsh`;
  entradas da paleta com R<0x56, G>=0x80, B<0x56 viram tons da cor (tabela HSV `dword_4D62C8`). `Cockpit.c` chama o
  próprio `sub_458430` (exportado no asm) e desenha `ext0`/`ext1` do `dsh07hd` depois do `dash`. **Não testado em jogo.**
- **Indigo (dsh04) digital**: NFS2SEN carga 0x4657A0 (sprites `dig0..9`, `digN`, `digR`, `digC`=°, `tach` 1x1),
  desenho 0x4644B0, string alinhada à direita 0x464770. Anexo 0x7C com 6 pontos: barra de rpm (266,332)-(371,338)
  (largura = rpm × 105 / `[[carro+0x2EC]+0xF0]`), "62°" fixo em x=368, velocidade (`%d`, ×`dword_512004`) em x=324,
  marcha ("RN123456"[byte carro+0x2DA]) em x=283, topo y=345. Implementado; **testado parado**: LCD mostra "1 0 62°"
  (`shots\lcd_10.png`). Não testado andando: nesta sessão nem vpad (RT/A) nem teclado aceleraram (Steam aberto com
  "Steam Xbox Controller" pode tirar o vpad do jogador 1). Backup: `nfs2se.exe.pre-lcd` na pasta do jogo.
  O usuário testou depois: LCD, cor do Mustang e capô do GT1 funcionam.
- **Marcha do F355 (dsh02)**: sprites `r   `, `n   `, `1   `..`6   ` (NFS2SEN 0x465A0F), desenha o da marcha atual
  (byte carro+0x2DA) na posição do cabeçalho. Testado: "1" no mostrador central (`shots\f355_04.png`).
- **Painel sob o retrovisor**: o painel é desenhado no `grClipWindow` do retrovisor (antes do clear dele), então o
  retrovisor cobre a arte (ex.: arco do Mustang); sem retrovisor, continua no recorte de tela cheia. Testado
  (`shots\mus_04.png`, Mustang com a cor amarela do Cala).
- Diagnóstico: env `NFS_DASH=N` mostra o painel N em qualquer carro e câmera (a tecla C não troca a câmera aqui).
- **Testes automáticos no nfs2se.exe**: o teclado não acelera/freia (mapeado no controle) → usar `tools\vpad`
  (`vpad.exe cmd.txt` antes do jogo; `pad.ps1 'rt 1' 'wait 2500' 'rt 0'`, LT = freio). Para captura, janela:
  `StartInFullScreen=0` (o config foi restaurado depois). Conferir cada menu com captura (Esc no menu = sair).

## Cheats (cheats.txt) (2026-11-21; `src\cheats.c/.h`, compartilhado pelas 4 versões)
- **Arquivo** `cheats.txt` ao lado do exe (escrito pelo launcher): `Chave=Valor`, comentários `;`/`#`, chaves sem
  diferenciar maiúsculas, arquivo/chave ausente = desligado. `PIONEER SLIP MAD RAIN CHASE KCJONES ROADRAGE RUSHHOUR SLOT
  HOLLYWOOD BOMBER FZR2000 TOMBSTONE` = 0|1; `SPECIAL=none|madland|schoolzone|vip|rexhour|go18..go51`.
- **Como funciona**: a cada apresentação (thread do jogo; trava simples porque o SEN apresenta de 2 threads), se o
  timer ocioso do menu principal mudou no último 1 s, escreve exatamente o que a rotina de cheat do jogo escreve
  (mesma trava: cfg+9 <= 1 e cfg+0xA == 0). As flags na RAM e o carro forçado são zerados a cada início do frontend,
  por isso a escrita se repete; cfg vai para o config.dat na saída do frontend (desbloqueio fica permanente, igual a
  digitar o código; pôr 0 depois não bloqueia de novo). cheats.txt é relido a cada entrada no menu principal.
  Não fazemos: som, mensagem do PIONEER, seleção do carro (cfg+0x1F) nem da pista (cfg+0x10) e o refresh da lista
  de pistas (o menu principal reconstrói a lista ao voltar de um submenu).
- **Assinatura**: 48 bytes do início da rotina de cheat + o `mov [timer], ebx` do menu; outro exe = desligado.
- **Log**: DDNGL `NFS2SEN-GL.log`; glidedash `glidedash.log` (só com `GLIDEDASH_LOG=1`); ddnfs e nfs2se `cheats.log`.
  Uma linha por entrada no menu principal (o que foi aplicado + cfg+1D/1C).

| | SEA (`NFS2SEA.EXE`) | SEN (`NFS2SEN(-GL).EXE`) | asm (`nfs2se.exe`, rótulos exportados) |
|---|---|---|---|
| rotina / tabela de saltos | 0x404E34 / 0x404DF0 | 0x404E04 / 0x404DC0 | sub_404E44 / off_404E00 |
| cfg (config.dat, +9 +A +1C +1D +1E) | 0x510B70 | 0x4E00C0 | byte_512DA9.. (base 0x512DA0) |
| timer do menu principal | 0x4E3914 | 0x4D4914 | dword_4E5914 |
| PIONEER SLIP MAD | 0x4E3508 0x4E3514 0x4E350C | 0x4D4500 0x4D4514 — | dword_4E5508 4E5514 4E550C |
| RAIN CHASE KCJONES | — 0x4E34F8 0x4E3504 | 0x4D450C 0x4D44F8 — | — dword_4E5500 4E5504 |
| RUSHHOUR ROADRAGE | 0x4E34FC 0x4E3500 | 0x4D4504 0x4D4510 | dword_4E54F8 4E54FC |
| SLOT (uma vez) | 0x4CFFA8 | 0x4C1E84 | dword_4D209C |
| carro forçado (2 bytes, ambos) | 0x4CFEF4/5 | 0x4C1DD0/1 | byte_4D1FE8/9 |

  BOMBER/TOMBSTONE/FZR2000: cfg+0x1D = máx(atual, 1/2/3). HOLLYWOOD: cfg+0x1C |= 1. SLOT: cfg+0x1E = 1 + flag.
  GOnn: 18 22 24 25 29 30 32 → 20 (o jogo também troca o 18). REXHOUR 0x2B + RUSHHOUR; MADLAND 0x2A, SCHOOLZONE 0x14,
  VIP 0x23 + RUSHHOUR + PIONEER. No asm a ordem do BSS difere (CHASE = dword_4E5500, não 4E54F8).
- **Testado** (2026-11-21, processo morto no fim, config.dat conferido igual ao backup): log + leitura da memória nas 4
  versões. NFS2SEN-GL: PIONEER+BOMBER, Bomber BFS aparece na seleção de carro. NFS2SEN: GO25 → 0x14 nos 2 bytes,
  HOLLYWOOD → Monolithic Studios na lista de pistas (após voltar de um submenu). NFS2SEA: MADLAND/KCJONES/RAIN(no-op).
  nfs2se: TOMBSTONE/MAD/SLOT/REXHOUR (log, cfg+1D=2). Não testado: efeito em corrida (RAIN, MAD, etc.), split/rede.
  (RAIN no 3dfx deixou de ser no-op: usa a tabela de clima por pista, ver "Chuva nas versões 3dfx".)
- **Teste em corrida** (2026-11-21, janela, capturas em `B:\DEV\src-zaps\cheats-test-shots\`; saves/configs
  restaurados do backup no fim, hashes iguais). Nenhum bug no cheats.c; nenhuma mudança de código.
  - Desbloqueios já na 1ª entrada do menu principal nas 4 versões (sem ida e volta de submenu): Monolithic Studios na
    lista de pistas (`gl_l2`, `sea_tracks`, `ns_04`), Bomber BFS/Tombstone/FZR 2000 na seleção de carro (`gl_cars`,
    `sea_cars`, `ns_cars`), opção "slot car" na seleção (`gl_08`, `sea_cars`, `ns_cars`). Corrida em Monolithic
    Studios no nfs2se (`ns_race1`).
  - PIONEER: aceleração da largada com acelerador cheio, mesma pista/carro, ligado vs desligado: NFS2SEN 116/168 vs
    83/116 em ~3/5 s (`sen_pioneer_speed_compare`); nfs2se 154/207 vs 102/142 (`nk_speed_compare`).
  - KCJONES (nfs2se): vidros do Calà com reflexo azul/roxo vs normal na mesma largada (`nk_car_compare`; no asm o
    bit 0x200 carrega a textura de cromo "chr1").
  - MAD (SEA e nfs2se): fumaça em forma de vacas/ovelhas (`sea_race2`, `ns_vip`).
  - RAIN (SEN): céu de tempestade + gotas em Proving Grounds, **igual no NFS2SEN e no NFS2SEN-GL** (revisto
    2026-11-21, ver "Chuva" abaixo). A suspeita "gotas somem sobre o 3D em OpenGL" (`gl2_r3_full`, `gl4_full`) era
    comparação de momentos diferentes: a chuva liga/desliga por trecho da pista e começa com as gotas no alto da tela.
    Em Mystic Peaks não vi gotas em nenhuma versão (só no NFS2SEN-GL testado).
  - SPECIAL: GO43 = jogador de T-Rex no NFS2SEN (`sen_trex`), GO23 = Audi no NFS2SEN-GL (`gl2_race`), MADLAND =
    jogador de casinha no SEA (`sea_race1`, "Secret Car"), GO34 = bonde e VIP = limusine no nfs2se (`ns_race1`,
    `ns_vip`). Como no jogo, os 2 bytes de carro forçado valem para o jogador (e o bit 0x1000 de tráfego especial).
  - SLIP, CHASE, ROADRAGE, RUSHHOUR: flags = 1 na RAM durante a corrida (SEN, SEN-GL, SEA; `mem` com
    ReadProcessMemory), efeito não confirmado visualmente (dirigindo pelo teclado/vpad não houve tráfego nem
    adversário perto para buzinar).
  - Reaplicação: uma linha de log por entrada no menu principal, também na volta da corrida (SEN-GL entrada 4, SEA
    entrada 4, nfs2se entrada 4); flags e carro forçado valem na corrida seguinte.
  - Saída limpa sem travar: pausa → QUIT TO SYSTEM → YES (SEN, SEN-GL, nfs2se) e menu principal exit → yes (SEA).
  - Limitação: SPECIAL trocado com o jogo aberto não desfaz o carro forçado até o próximo início do frontend (as
    flags da RAM idem); igual a digitar o código. O launcher escreve o cheats.txt antes de abrir o jogo.

## Chuva (cheat RAIN) no NFS2SEN-GL (2026-11-21; sem mudança de código)
- **Como o SEN desenha**: flag RAIN 0x4D450C → bit 0x40 das flags da corrida (parâmetro 0x14 montado em 0x406B1C),
  guardadas em 0x4DF538 (testes `test byte [0x4DF538],40h` em 0x475297..0x476371 = módulo da chuva). 40 gotas de
  0x18 bytes em `[0x51BBC8]` (+0 y, +2 comprimento/passo, +4 próximo, +8 tipo 0x11, +0xC cor = índice de 0xFF848484 via
  0x47811C, aqui 0x90; +0xE/+0x10 x0,y0, +0x12/+0x14 x1,y1). Intensidade por vista `[0x51BB88+4v]` (16.16, sobe
  aos poucos) e modo `[0x51BB90+4v]` (0 = sem chuva: túnel, floresta; 1 = chuva). A lista é 2D: 0x447090 a põe
  na frente da lista do HUD (0x4E0B3C), desenhada depois do 3D por 0x470D20 (tabela de tipos `[0x51AC0C]`, tipo
  0x11 → 0x471040 → linha opaca 0x48CAC0 direto no buffer). Na vista cockpit ainda há as gotas no para-brisa.
- **No DDNGL**: as linhas são escritas com a cor 0x90 por cima dos sentinelas, então o composto já as mostra sobre o
  3D. Conferido com ReadProcessMemory: 68-74 pixels 0x90 no buffer principal com y até 347 (sobre o 3D). Capturas
  com chuva firme: `B:\DEV\src-zaps\cheats-test-shots\rainfix_compare_chase.png` e `rainfix_compare_cockpit.png`
  (NFS2SEN-GL × NFS2SEN, mesma pista; `rainfix_sen_chase_full` = NFS2SEN logo no início da chuva, gotas só no céu,
  como `gl4_full`). Única diferença: o filtro bilinear do quadro 2D deixa as gotas um pouco mais suaves
  (`NFS2_GL_NEAREST2D=1` deixa nítido).
- **Glide**: ver "Chuva nas versões 3dfx" abaixo. (Correção: antes estava escrito aqui que o Glide não tem chuva;
  errado. O 3dfx não tem o módulo de gotas do software nem usa a flag do cheat, mas tem chuva própria por pista.)

## Chuva nas versões 3dfx (nfs2se.exe e NFS2SEA.EXE) e cheat RAIN (2026-11-21; `src\cheats.c`)
- **No jogo, sem cheat** (nfs2se.exe, janela): Proving Grounds chove desde a largada (gotas brancas em forma de
  lágrima como sprites, mais manchas d'água "na lente"): `B:\DEV\src-zaps\cheats-test-shots\rain3dfx_06.png`,
  `_07` (manchas), `_09`, `_10`. A flag do cheat RAIN do jogo (SEA 0x4E3510, asm dword_4E5510) continua sem efeito.
- **O que decide**: tabela estática por pista, 9 entradas × 24 bytes, SEA `0x4D3220`, asm `byte_4D5404` (no
  nfs2se.exe atual em 0x4B9D9E), índice = id da pista (SEA `0x50FFEC`, asm `dword_51221C`). +0 tipo (0 nada, 1
  chuva, 2/3/4 outros sprites; 2 provavelmente neve), +2/+4/+6 trecho início/fim/rampa (tudo 0 = pista inteira; asm `sub_437B70`),
  +8..+0x14 janela de tempo em que a chuva some e volta (asm `sub_437C20`). Lida ao carregar a pista (SEA
  0x436261, asm `sub_437D10` → tipo em SEA `0x508674` / asm `dword_50A8A4`; parâmetros do tipo em asm
  `dword_4D5300 + 0x34*tipo`). Texturas `DRP%d`/`SPL%d` (gota/respingo do tipo) vêm de
  `GAMEDATA\TRACKS\SE\SKY.FSH`, que tem DRP1..4 para todas as pistas (asm `sub_438140`).
- **Ids** (tabela asm `dword_419F90` id → posição no menu; conferido em jogo: 0, 6, 7): 0 Proving Grounds (chuva
  na pista toda, com pausas pela janela de tempo), 2 Outback (tipo 3 no trecho 0x546-0x5AA), 3 Pacific Spirit
  (chuva na pista toda, com pausas), 4 Last Resort (chuva no trecho 0x258-0x2E4), 5 North Country (nada),
  6 Mediterraneo (nada), 7 Mystic Peaks (tipo 2, provavelmente neve (não visto), trecho 0x226-0x6FE), 8 Monolithic Studios (tipo 4, trecho
  0xC9-0x141). Tabela idêntica no SEA e no nfs2se.exe; o NFS2SEN não tem essa tabela.
- **Cheat RAIN=1 no 3dfx**: `CheatAddrs.weather` (SEA 0x4D3220; nfs2se `&byte_4D5404`, exportado no asm). Na
  1ª chamada confere as 2 primeiras entradas e guarda a tabela original; enquanto o menu principal roda (mesma
  trava cfg+9/cfg+0xA), RAIN=1 põe tipo 1 com trecho 0 (pista inteira) em TODAS as entradas, inclusive tipos 2/3/4 (pedido do usuário; janela de
  tempo mantida); RAIN=0 = tabela original. Log: `RAIN(weather table)`.
- **Testado** (janela, saves restaurados no fim): nfs2se.exe RAIN=1 em Mediterraneo (sem chuva original) chove
  (`rain3dfx_37`, `_38`; memória: id 6, tipo 1); Mystic Peaks segue com o tipo 2 original (`rain3dfx_26`, id 7);
  NFS2SEA.EXE (glidedash) RAIN=1 em Mediterraneo chove (`rain3dfx_55`, id 6 / tipo 1 em 0x50FFEC/0x508674).
  Não testado: RAIN=0 depois de 1 com o jogo aberto (código restaura a tabela), Pacific Spirit/Last Resort/North
  Country em jogo, rede/tela dividida. Launcher: RAIN agora aparece para as 4 versões (texto novo nos 7 idiomas).

## Resolução da tela cheia `FullScreenSize` (2026-11-21; 3 versões + launcher)
- **Chave** `FullScreenSize=LxA` (vazio/0 = resolução do monitor, padrão). Só em tela cheia; o modo de vídeo do Windows
  não muda: o jogo é desenhado nesse tamanho (ajustado à proporção da imagem) e ampliado/reduzido para o monitor.
  - NFS2SEN-GL: `DDNGL.txt`; `src\glrender.c` desenha num FBO RGBA8 (o alfa guarda a cobertura GL como antes) e faz
    `glBlitFramebuffer` linear para a janela em `endPresent`. Funções de FBO opcionais (sem elas desenha no tamanho da janela).
    Ignorada com `Windowed=1`. Log: `FullScreenSize: picture WxH scaled to ...`.
  - nfs2se.exe: `nfs2se.conf` (`src\Wrapper.c` lê; `src\Glide2x\OpenGL2.c` `createFrameBuffer` usa o tamanho quando a
    janela está em tela cheia, inclusive após Alt+Enter; filtro linear). `FixedRenderingSize` 1/2 tem prioridade; o launcher
    grava `FixedRenderingSize=0` (a linha "tamanho da renderização" saiu do launcher por duplicar resolução).
  - NFS2SEA: `glidedash.txt`; `glidedash\aspect.c` `dgVoodooSync` escreve `[Glide] Resolution = h:L, v:A` (4:3 cabe dentro;
    "4:3 esticada" usa tudo; widescreen como antes mas a partir de L x A). Ignorada se `FullScreenMode=false`.
  - NFS2SEN (software puro): não se aplica (sempre 640x480 por software).
- **Launcher**: linha "Resolução da tela cheia" (aparece só com modo = Tela cheia) e "Tamanho da janela" (só com Janela);
  `Opt.Visible` + `Opt.Relayout` reconstroem a página ao trocar o modo. Lista: nativa, 640x480/800x600/1024x768 e
  4:3, 16:9 (até 4K), 16:10, 21:9 (até 5120x2160); a janela usa a mesma lista sem as três menores.
- **Testado** (3840x2160, 960x540): NFS2SEN-GL corrida ok (3D, HUD, 16:9); nfs2se.exe menu ok e mais suave que nativo;
  NFS2SEA menu ok, dgVoodoo.conf `h:960, v:540` e volta a `h:3840, v:2160` sem a chave. Não testado: corrida no nfs2se.exe
  e no NFS2SEA com a chave, 4:3 com a chave no NFS2SEA.
- Captura de tela cheia do nfs2se.exe/NFS2SEA: `tools\dupshot\dupshot.exe out.bmp [x y w h]` (DXGI Desktop Duplication);
  `CopyFromScreen`/`shotfull.ps1` devolve imagem velha nesses exes em tela cheia.

## Filtro de texturas (AF), ampliação xBR e nitidez CAS (2026-11-21; nfs2se.exe, NFS2SEN-GL, launcher)
- **nfs2se.exe** (`nfs2se.conf`; repo NFSIISE `src\Glide2x\OpenGL2.c`, `Xbr.c`, `src\Wrapper.c`):
  - `Anisotropy=0|1|2..16`: 0 = original (bilinear sem mipmaps: asfalto/grama cintilam ao longe); 1 = trilinear;
    2..16 = `GL_TEXTURE_MAX_ANISOTROPY` (mipmaps por `glGenerateMipmap` após cada envio, inclusive texturas de paleta).
  - `TextureUpscale=1|2|4`: xBR 2x nível 2 (implementação própria das regras do Hyllian, MIT; 4x = 2x duas vezes) no
    envio da textura. O código do xBRZ é GPLv3: não usado (o projeto é MIT). Texels transparentes recebem a cor dos
    vizinhos antes (sem borda escura em recortes/mipmaps). Carregamento da pista com 4x: normal (< 5 s).
  - `Sharpen=0..100`: CAS (AMD FidelityFX, MIT) no shader de apresentação (`g_fShaderDispSrc`), em texels do framebuffer.
  - Com tudo desligado o caminho de envio é o original (16 bits direto). A luz de freio (alfa 254) continua funcionando.
- **NFS2SEN-GL** (`DDNGL.txt`; `src\glrender.c`): `TextureFilter=0|1|2|4|8|16` = pontual / bilinear / filtro de distância
  do shader com até N amostras no eixo maior da projeção do pixel (4 no menor). Sem a linha = 4 (comportamento antigo;
  `NFS2_GL_*` ainda valem). `Sharpen=0..100` = CAS: o quadro vai para o FBO (o mesmo do FullScreenSize) e o CAS desenha na
  janela. Texturas de paleta: xBR não se aplica (misturar índices não dá cor válida). 16x: 64 fps (limite) a 4K.
- **NFS2SEA**: dgVoodoo no modo Glide só tem pontual/bilinear (anisotrópico do dgVoodoo é só DirectX); sem CAS.
- **Launcher**: "Filtragem de textura" (pixelado, bilinear, trilinear [nfs2se], anisotrópico 2x-16x; padrão AF 16x),
  "Ampliar texturas" (nfs2se: desligado / xBR 2x / 4x) e "Nitidez (CAS)" (0/25/50/75/100%).
- **Testado** (4K, Monolithic/start): contraste local médio do recorte da pista: original 12,0 (ruído) → AF16 9,3 →
  +xBR4x 9,9 → +CAS50 19,0 → +CAS100 28,0. Capturas por `tools\dupshot`. Não testado: jogo andando em todas as pistas.

## Contorno escuro em postes/árvores e lanternas da IA sumindo (2026-11-21; `src\ddraw_gl.c` present)
- **Causa**: o jogo desenha o quadro no buffer dele (polígonos gravados) e o copia para a superfície primária em
  faixas de linhas, um Unlock por faixa (linhas 0-36, 37-106, 107-169, 170-232, ...). O DDNGL apresentava na primeira
  faixa: a geometria GL nova sobre uma máscara de sentinelas quase toda do quadro anterior. Objetos em movimento
  ficavam um quadro fora da máscara: a parte da máscara sem GL mostrava o fundo (contorno escuro ao lado de postes,
  refletores e árvores, crescendo de perto) e a parte do GL fora da máscara era cortada (lanternas dos carros da IA
  sumindo por um quadro). Parado, não aparecia.
- **Correção**: com polígonos novos o quadro fica pendente e é apresentado no primeiro Unlock que não muda a imagem
  (cópia terminada) ou quando chegam polígonos do quadro seguinte (limite de 12 Unlocks). Entre quadros 3D, Unlocks
  só com o HUD continuam pulados. 64 fps mantidos.
- **Testado** (Proving Grounds, acelerando até ~100 km/h, 4K): poste e refletor batem com a máscara de perto (antes
  ~5 px de 640 de diferença); vértices exatos, filtro e textura estavam certos. Lanternas da IA: não reproduzido
  isoladamente, mesma causa. Não é regressão do AF/CAS (DLL antiga igual).
- **Diagnósticos novos**: `NFS2_GL_MASKEDGE=1` (borda da máscara em verde sobre a imagem), `=2` (só o GL + borda);
  `NFS2_GL_TRACEU=n` (cada Unlock: mudou?, linhas alteradas, polígonos); `NFS2_GL_WATCHUV=n` (+ `NFS2_GL_WATCH`):
  u/v de itens transparentes grandes e colunas opacas da textura. `tools\dupshot\dupshot.exe prefixo x y w h n`
  captura n quadros seguidos.
- **Tela preta de 1 quadro (2026-11-21)**: a limpeza do cache de texturas (a cada 600 apresentações) zera a lista de
  polígonos; um Unlock só com o HUD antes do próximo quadro 3D era apresentado sem geometria GL (área toda de
  sentinela = preta). "Em corrida" agora = polígonos gravados nos últimos 30 Unlocks, não `polyCount`.
  Ainda acontecia às vezes (2026-11-22): `glrPresent8` agora não apresenta um quadro de corrida com mais de 1/8
  da imagem em sentinela e sem geometria (ou < 32 polígonos): fica o quadro anterior (no máximo 3 seguidos; log
  "present: frame N held"). Em 2 corridas longas não houve nenhum. `NFS2_GL_BLACKDET=1` lê 3 linhas da imagem final
  e registra quadros quase todo pretos depois de um normal (com o estado do apresentador).
- **Pisca-pisca restante nos carros da IA (painel preto entre as lanternas da McLaren F1 aparecendo aos pedaços,
  frente do carro)**: é do próprio jogo. O NFS2SEN.EXE puro faz igual em 640x480 (burst `dupshot` quadro a quadro):
  os polígonos coplanares do carro (painel/lanternas sobre a traseira) são ordenados pelo pintor a cada quadro e a
  ordem se inverte quando as profundidades quase empatam; o GL segue a ordem do jogo, então mostra o mesmo, maior.
  Carros e objetos saem pelo mesmo chamador (0x4718EE modo 4). Correções possíveis (não feitas): ordenação estável
  no jogo, ou depth buffer só para os carros no GL com decalques (polígonos menores coplanares) à frente.
  Tentativa descartada: dilatar a máscara 1 px no rasterizador (sentinela fora do span) derruba o jogo na rotina
  de sprites 0x491784 (lê o buffer) e nem atinge esse caso (o painel fica dentro da silhueta).
- `NFS2_GL_NOCULL=1` (diagnóstico): não descarta os polígonos que o rasterizador pulou. `tools\flicker.cs/.exe
  prefixo n [limiar]`: acha picos de 1 quadro numa rajada do dupshot.

## Carros da IA piscando: painel/lanternas aos pedaços e buracos com o asfalto (2026-11-21)
- **Causa**: o `DetailLevel` 2/3 mantinha o modelo detalhado dos carros até 60/200 m. Esse modelo tem camadas
  sobrepostas (cópia da face traseira ~1 % mais perto com outra textura: painel, lanternas) e a ordenação de trás
  para frente do renderizador por software não as ordena de longe: o painel aparecia inteiro, aos pedaços ou sumia
  e surgiam buracos mostrando o asfalto (o NFS2SEN.EXE puro faz igual; o jogo original vira "meio carro buraco").
- **Correção** (`src\detail.c`): `CarDetailDistance=metros` (1..1000, DDNFS.txt/DDNGL.txt; vazio = a do nível,
  10/25/60/200 m) dá a distância do carro detalhado separada da distância da pista. Launcher: linha "carro
  detalhado" (padrão 25 m; perto = estável, longe = mais detalhe e a piscada do jogo original).
- **Tentado e revertido (2026-11-21)**: reordenar decalques coplanares no GL (`polyOrder`) e depth buffer para
  carros/chão (`OBJDEPTH`): a profundidade do chão trouxe de volta o zigue-zague da linha amarela depois do GO e
  cortou árvores atrás de prédios. Voltamos ao 7d43b92 + `CarDetailDistance`.
- **Haste na lateral dos carros de longe (modelo simples)**: faces laterais do modelo de LOD baixo, vistas quase de
  perfil, projetam um filete que sai do carro. O corte (`drawGeometry`: polígono de objeto modo 4 mais fino que 1 px
  de 640 e mais alto que 3) **fica desligado** (`NFS2_GL_DROPSLIVERS=1` liga): muros e muretes da pista são polígonos
  de objeto do mesmo tipo e, vistos de lado no fim de uma curva, sumiam (buraco mostrando o céu, confirmado com a
  DLL antiga 907d832 e com o diagnóstico de magenta). Limitar a 8 m² não bastou (muretes têm peças menores).
- Diagnóstico: Scroll Lock no jogo (ou `NFS2_GL_DIAG=n` ao abrir) cicla 0 normal, 1 magenta onde nenhum polígono GL
  cobre a área 3D, 2 + sem o corte das hastes, 3 + sem descartar o que o rasterizador pulou. `NFS2_GL_SLIVERLOG=n`
  lista os polígonos cortados (área em m²). Teclas F do jogo estão todas ocupadas (F11 reseta o carro).

## Trânsito em todos os modos `TRAFFIC=` (2026-11-22; `src\cheats.c`, 4 versões + launcher)
- **Regra do jogo** (montagem da corrida: SEA 0x405DE4.., SEN 0x406144.., asm `sub_405DD4`): só cria trânsito se
  cfg+0x58 == 0 (item traffic do menu de adversários), cfg+0x56 != 2 (number ≠ full grid), cfg+0xA == 0 (single
  race) e cfg+0x10 != 0 (pista ≠ Proving Grounds). Quantidade: 4 carros; RUSHHOUR 11 (10 com adversário, −1 no
  split) = sempre 12 carros no total. O menu de adversários (asm ~0x40EE39) apaga o item com full grid ou
  Proving Grounds (guarda cfg+0x58 em cfg+0x59; bit 1 de byte_4D3198 = item apagado); o setup (asm ~0x41140F)
  força cfg+0x58 = 1 em tournament/knockout. Trava da escolha de carro no tournament é do jogo (não mexemos no frontend).
- **Patch** (`trafficSet`, aplicado a cada entrada no menu principal, fora da trava dos cheats): confere os bytes
  (`test al,al; jnz` + `cmp [],2; jz` + `cmp [],0; jnz` + `cmp [pista],0` e `xor ebx,ebx; test edi,edi; jle`, alvo
  `mov dword [ecx],0Dh`). TRAFFIC=1: NOPs nos 3 primeiros testes e a entrada do laço vai para um stub
  (VirtualAlloc) que limita edi = min(edi, 12 − esi), esi = carros já postos. TRAFFIC=2: `jnz` → `jmp` (sem
  trânsito). 0 = bytes originais. Endereços: SEA 0x40625A / 0x4062E5, SEN 0x4065BA / 0x406645, nfs2se rótulos
  exportados `nfs2TrafficTest` / `loc_4062F5` no asm.
- **Testado**: NFS2SEN-GL, single race full grid em Mediterraneo (8/8) carrega sem travar (log `TRAFFIC=1 (every
  mode)`); o usuário dirigiu e viu trânsito; Proving Grounds sem trânsito (esperado). Não testado: rede (usar a
  mesma opção nos dois PCs), split screen, SEA/nfs2se/SEN em corrida (compilados, bytes conferidos).

## NFS2SEA em tela cheia travou o PC (2026-11-22 05:05; investigação só lendo logs, sem reproduzir)
O que houve: `tools\lshot_batch.ps1` → `lshot.ps1 -Full` job `aa_2x_glide` abriu o NFS2SEA (glidedash → dgVoodoo 2.87.6,
D3D11 `d3d11_fl10_1`, `FullScreenMode=true`, `[Glide] Resolution=h:3840, v:2160` escrito pelo glidedash, `Antialiasing=2x`,
`ForceVerticalSync=true`; monitor 3840x2160 143 Hz, RTX 5070 Ti driver 32.0.16.2124). Tela preta; sem Alt+F4/finalizar processo;
reset pelo botão às 10:12.

**Evidências**
- O Windows **não morreu**: System tem Windows Update às 07:09 e NTP às 08:19; às 10:10:42-44 começou um **desligamento/logoff**
  (winsrvext 100 "steamwebhelper atrasando o desligamento", Winlogon 7002) que não terminou → reset → Kernel-Power 41 / 6008.
  O "09:36" do 6008 é só o último carimbo de vida gravado pelo kernel, não a hora do travamento.
- **Nenhum** TDR/erro de GPU na janela 05:05-10:12 (nvlddmkm, Display, dxgkrnl, WHEA, BugCheck); `C:\Windows\LiveKernelReports`
  vazio; nenhum AppHang/crash do NFS2SEA no Application nem no Monitor de Confiabilidade (os `nvlddmkm 153` das 03:24 são antes do lote).
  → não foi travamento do driver nem do kernel: foi **um processo em tela cheia exclusiva que parou de desenhar e não saía**.
- `aa_2x_glide_wait.png` (preto, 2329 bytes) gravado às **10:10:36**, mas o laço do menu no `lshot.ps1` tem prazo de 150 s e não há
  "main menu not found" no log: o script ficou **5 h preso dentro de uma única captura** (`SnapWith`: `dupshot.exe` sem tempo limite
  ou `PrintWindow`, que manda mensagem síncrona para a janela travada) e só voltou quando o logoff das 10:10 derrubou o jogo.
  Por isso o `finally` (Stop-Process + restaurar configs) não rodou.
- O NFS2SEA já trava em tela preta na abertura ~1/3 das vezes (PORTING_NOTES do nfs-recompiled: "log para em gamma 1000/1000",
  ou seja logo depois do `grSstWinOpen`; com ou sem as mudanças do glidedash). Sem `GLIDEDASH_LOG=1` (o lshot não liga) não há
  `glidedash.log` desta execução (o arquivo é de 21/11).
- Antialiasing não parece ser a causa: 4x em tela cheia funcionou em `p4_glide` (04:38) e `exe_glide` (04:43), `off` às 05:04.
  O que foi **inédito** em `aa_2x_glide`: abriu **~4 s depois de matar à força (Stop-Process) outro NFS2SEA em tela cheia exclusiva**
  4K (`aa_off_glide`); nas outras vezes o processo seguinte era outra versão. Matar com TerminateProcess não desfaz o modo exclusivo
  de forma limpa (dgVoodoo não chama `SetFullscreenState(FALSE)`), e reabrir durante essa volta é uma corrida conhecida no DXGI.

**Causa provável**: o travamento intermitente da abertura do NFS2SEA (provavelmente favorecido pelo reinício 4 s depois de um kill
em tela cheia) aconteceu desta vez em **tela cheia exclusiva**. Em janela isso é inofensivo (mata-se o processo); em tela cheia a
janela preta fica por cima de tudo (Gerenciador de Tarefas não aparece), o processo não responde ao Alt+F4, e o `lshot.ps1`, preso
numa captura sem tempo limite e chamando `SetForegroundWindow` no jogo, não conseguiu matá-lo. Não testado: se o processo estava
preso em modo kernel (impossível de matar) ou só em modo usuário; o desligamento que não terminou sugere o primeiro.

**Mitigações propostas** (1 e 3 implementadas em 2026-11-22, ver abaixo; 2 não testada)
1. Automação (`lshot.ps1`, `gdtry.ps1`): NFS2SEA **nunca** `-Full` sem o usuário; tempo limite em toda captura (`dupshot.exe`
   via `Start-Process -PassThru` + `WaitForExit(5000)` + kill; `PrintWindow` trocado por `PrintWindow` em thread com timeout ou
   pulado para o NFS2SEA, que já usa `gdi`); watchdog de lote: menu não visto em 150 s → matar e **parar o lote** (sem novas tentativas);
   fechar com `CloseMainWindow()` e esperar 5 s antes do `Stop-Process`; esperar ≥10 s depois de fechar um jogo em tela cheia
   antes de abrir outro.
2. dgVoodoo: `[GeneralExt] FullscreenAttributes = fake` (tela cheia "falsa" = janela do tamanho da tela, sem troca de modo
   exclusiva → um travamento não toma o monitor; Alt+Tab e Gerenciador de Tarefas funcionam). Atenção: a janela sem borda do
   *modo janela* (`WindowedAttributes=borderless`) dava crash de heap no `AcGenral.DLL`; o `fake` é outro caminho, precisa de teste.
3. glidedash: thread vigia na DLL (já carregada antes do jogo): se não houver `grBufferSwap` por ~15 s depois do `grSstWinOpen`,
   gravar no `glidedash.log` o EIP/pilha da thread principal (diagnóstico do travamento de 1/3) e então `ShowWindow(SW_MINIMIZE)` +
   `TerminateProcess(GetCurrentProcess())`. Se o processo estiver preso no kernel isso não salva, mas mostra onde trava.
4. Para o usuário, se acontecer: Ctrl+Alt+Del funciona (tela segura) → "Sair"/"Reiniciar"; esperar ~1 min antes do botão.
Plano de teste (com o usuário presente): primeiro o item 3 só com log em **modo janela** (repetir a abertura ~10x para pegar o travamento
de 1/3), depois `fake` em tela cheia com watchdog, nunca sem alguém na frente do PC.

**Implementado (2026-11-22)**
- Vigia no glidedash (`B:\DEV\nfs-recompiled\glidedash\watchdog.c`; ganchos `grSstWinOpen`, `grBufferSwap`, `grSstWinClose`
  em `proxy.c`). `glidedash.txt` `HangWatchdog=<s>` (padrão 20, 0 desliga; linha comentada no `glidedash.txt` e opção "Fechar o jogo se travar" em avançado no launcher, 0/10/20/30/60 s). Com a janela Glide
  aberta, o jogo em primeiro plano (ou a janela "Ghost" que o Windows põe no lugar de uma janela travada, se o jogo estava na
  frente no último quadro) e nenhum `grBufferSwap` por 20 s: grava `glidedash_hang.log` (sempre, sem `GLIDEDASH_LOG`) com EIP e
  endereços de retorno da pilha da thread que desenha e da que abriu a janela, minimiza (`ShowWindowAsync`) e
  `TerminateProcess(0xDEAD)`. Com Alt+Tab (jogo fora da frente) não age. Com `GLIDEDASH_LOG=1` registra a thread dos quadros e as
  pausas > 3 s (em degraus de 2 s).
  - Descoberto no teste: **o NFS2SEA desenha numa thread diferente da que chama `grSstWinOpen`** (a da janela fica em
    `NFS2SEA.EXE+87eec`, laço de mensagens). O 1º teste congelou a thread errada e o vigia (corretamente) não agiu.
- `tools\lshot.ps1`: `dupshot.exe` com limite de 5 s; janela que não responde (`IsHungAppWindow`/`SendMessageTimeout` 1 s) não
  recebe `PrintWindow` nem `SetForegroundWindow` (só `gdi`); 30 s sem responder → `STOP` no log, solta as setas, mata, restaura
  configs, sai com código 3 (o lote para); `Stop-Game` espera o processo sair (10 s, senão `STOP`) e no NFS2SEA espera mais 10 s;
  NFS2SEA com `-Full` recusa sem `-UserPresent`. O `lshot_batch.ps1` já pulava NFS2SEA/tela cheia e para o lote em falha.

**Testado (NFS2SEA em janela 2560x1440, usuário presente)**: 8 aberturas até o menu + 1 corrida (Mystic Peaks) sem falso
alarme — maior pausa sem quadro 5,4 s (intro/menu; o carregamento da corrida ficou abaixo de 4 s). Travamento simulado
(thread dos quadros suspensa no menu): log gravado e jogo fechado sozinho em 21 s; pilha da thread dos quadros parada em
`DINPUT.dll+77d5` ← `NFS2SEA.EXE+20658` (era só o ponto onde a suspensão a pegou). Trava do `-Full` testada (recusou sem abrir o jogo,
`dgVoodoo.conf` intacto); `Responds` testado numa janela do Explorer.
**Não testado**: o travamento real de 1/3 (não aconteceu nas 8 aberturas), tela cheia exclusiva, travamento preso no kernel
(aí o `TerminateProcess` pode não completar), `FullscreenAttributes = fake`. Se o travamento real acontecer, o
`glidedash_hang.log` diz onde — mandar para análise.
