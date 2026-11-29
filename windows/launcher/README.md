# NFS2SE Launcher

Launcher para a pasta `NFSIISE 1.4.0` (Need for Speed II SE): escolhe qual dos quatro executáveis abrir e edita,
por menus, as opções que hoje ficam em arquivos `.txt`/`.conf`. Visual inspirado no menu do jogo; textos em
português, inglês, francês, alemão, italiano, espanhol e sueco (o mesmo menu de idioma muda o `install.win` do jogo).

**Requer o jogo original**: nenhum arquivo do jogo nem capturas de tela ficam neste repositório.

## Versões
| Botão | Executável | Arquivos que o launcher edita |
|---|---|---|
| Software (DirectDraw) | `NFS2SEN.EXE` (+ `ddnfs.dll`) | `DDNFS.txt` |
| Software + OpenGL | `NFS2SEN-GL.EXE` (+ `DDNGL.dll`) | `DDNGL.txt` |
| 3dfx Glide (dgVoodoo) | `NFS2SEA.EXE` (+ dgVoodoo2 `Glide2x.dll` / glidedash) | `glidedash.txt`, `dgVoodoo.conf` |
| 3dfx Glide + OpenGL | `nfs2se.exe` (zaps) | `%AppData%\.nfs2se\nfs2se.conf` |

Todas: `install.win` (idioma), `wsockipx.txt` / `nfs2se.conf` (rede). NFS2SEN, NFS2SEN-GL e NFS2SEA são abertos com
afinidade de 1 núcleo (como o `Jogar 3dfx (Glide).bat`).

## Opções por seção
- **vídeo**: proporção (4:3 com barras, 4:3 esticado, 16:9, 16:10, 21:9) com avisos (texturas 2D esticadas;
  laterais da pista sumindo no modo software), tela cheia/janela, tamanho da janela, VSync,
  filtragem de textura, antisserrilhamento (dgVoodoo).
- **cockpit** (versões Glide): painel liga/desliga, altura da estrada.
- **detalhes**: `HighDetail` (NFS2SEN-GL, NFS2SEA).
- **som**, **controle**, **avançado** (nfs2se.exe): interpolação, zona morta, botões Esc/F11/F12, eixos, D-pad,
  um núcleo, tamanho de renderização.
- **rede**: portas, broadcast, IPX sobre UDP, GUID do NFS2SEA.
- **truques** (`cheats.txt` na pasta do jogo, lido pelas 4 versões; criado com comentários se não existir): cada
  truque liga/desliga sozinho (sem "liberar tudo"), em grupos. *Desbloqueios* (Monolithic Studios, Bomber BFS,
  FZR 2000, Tombstone): permanentes, ficam no `config.dat` do jogo e desligar depois não bloqueia de novo.
  *Efeitos* (a cada corrida): motor mais forte, pista escorregadia, buzina derruba oponentes, modo perseguição,
  modo slot, mais trânsito, chuva (só versões software), fumaça de animais e reflexos/céu coloridos (só Glide);
  os que não valem para a versão escolhida ficam ocultos. *Carro especial* (`SPECIAL`, uma escolha só):
  none, madland/schoolzone/vip/rexhour (tipos de trânsito) ou go18..go51 (veículos).

Os arquivos são reescritos só nas linhas alteradas (comentários e codificação preservados).

## Build
```
.\build.ps1            # csc do .NET Framework 4 (vem no Windows) -> build\NFS2SE Launcher.exe e copia para o jogo
.\shots.ps1            # copia as capturas (JPG) para <jogo>\launcher\shots
.\logo.ps1             # logo oficial (arquivo do usuário) sem o fundo preto -> <jogo>\launcher\logo.png
```
Teste de layout sem abrir janela: `"NFS2SE Launcher.exe" --shot saida.png <seção> <versão> <idioma> [linha]`
(seções: version video cockpit details sound controls network advanced cheats; versões: sw swgl glide glidegl;
idiomas: pt en fr de it es sv).

Preferências do próprio launcher (versão escolhida e idioma): `<jogo>\launcher\launcher.ini`.
