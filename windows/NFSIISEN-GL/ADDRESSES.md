# Endereços do NFS2SEN.EXE do NFSIISEN 1.4.0

Exe: `B:\DEV\NFSIISE 1.4.0\NFS2SEN.EXE`, SHA-1 `b22bafba327a9043e623790a4a28c5bee7c0a7e2`
(é o "Destination SHA-1" de `src-zaps\NFSIISEN\nfs2sen-patch.txt`). Base fixa 0x400000.
Referência: `nfs-recompiled\nfs2se\nfs2sen.exe` (o exe usado pelo recompilado, outra build:
AUTO 8 KB menor, quase todos os bytes deslocados).

| Seção | original (recompilado) | NFSIISEN 1.4.0 |
|---|---|---|
| AUTO (código) | 0x401000, 0xB3E00 bytes | 0x401000, 0xB5E00 bytes |
| DGROUP | 0x4B7000 | 0x4B9000 |
| .bss | 0x4D2000 | 0x4D4000 |

## Como foram achados

`tools\pesig.exe match <orig> <alvo> <va> <len>` compara a função do exe original com cada
posição do código do alvo, **ignorando os dwords relocados** (tabela `.reloc` do original),
e imprime o melhor resultado e, para cada dword relocado da função, o valor original → o valor
na mesma posição do alvo (é assim que os globais foram mapeados). Também lista os destinos
dos `call`/`jmp rel32`. `tools\disasm.ps1` desmonta um trecho (llvm-objdump) para conferir.

| Função (orig → 1.4.0) | Comprimento comparado | Bytes iguais (não relocados) | 2º melhor |
|---|---|---|---|
| entrada de polígono 0x48E45C → **0x49291C** | 0x4C0 | 1131/1136 | 122 |
| sub_48DE40 (tabela de arestas) → 0x492300 | 0xE4 | 212/212 | 21 |
| sub_48DF24 (scan, caminho 1) → 0x4923E4 | 0x100 | 240/240 | 89 |
| sub_48E180 (scan, caminho 2) → 0x492640 | 0x100 | 224/224 | 89 |
| sub_48E3D4 (prepara textura) → 0x492894 | 0x88 | 103/104 | 18 |
| spans da tabela A (8) 0x4A1498.. → 0x4A3458.. | 0x40..0x60 cada | 100% cada | — |

Os `call` dentro da entrada de polígono batem com as outras funções (ex.: +0x22F call
0x48DE40 → 0x492300, +0x28D call 0x48E3D4 → 0x492894, +0x2A9 call 0x48DF24 → 0x4923E4).
Prólogo da entrada no 1.4.0: `56 57 55 83 EC 3C` (push esi/edi/ebp; sub esp,3Ch), termina com
`ret 8` — o gancho confere esses 6 bytes antes de instalar.

## Globais

| Uso | original | 1.4.0 | Evidência (offset na entrada de polígono, salvo indicação) |
|---|---|---|---|
| tabela de arestas (ponteiro) | 0x4CA704 | **0x4CC948** | +0x1E, +0x227, +0x3F3 |
| tabela de spans A (8 entradas) | 0x4CA740 | **0x4CC984** | +0x35 `mov eax,[4*edx+tab]` |
| tabela de spans B (8, sombra 15/16) | 0x4CA760 | **0x4CC9A4** | +0x50 |
| span atual | 0x4CA73C | **0x4CC980** | +0x3A, +0x55 |
| clip xmin | 0x4C84DC | **0x4CA6C8** | +0xF3, +0x15F |
| clip ymin | 0x4C84E0 | **0x4CA6CC** | +0xD3, +0x17B |
| clip xmax | 0x4C84E4 | **0x4CA6D0** | +0xE3, +0x16F |
| clip ymax | 0x4C84E8 | **0x4CA6D4** | +0xC7, +0x187 |
| nível de sombra (byte) | 0x4C84EC | **0x4CA6D8** | +0x40 |
| tipo de textura esperado (byte) | 0x4C84ED | 0x4CA6D9 | +0x266 |
| base do buffer de desenho | 0x4C84F0 | **0x4CA6DC** | sub_48DF24 +0x24 |
| tabela de remapeamento de cor (256 bytes) | 0x4CA480 | **0x4CC73C** | span 4 (0x4A3B48) +0x40 `mov al,[eax+tab]` |
| ponteiro da tabela de translucidez | 0x4CA680 | 0x4CC93C | span 7 (0x4A4228) +0x38 (não usado pelo gancho) |
| linhas do buffer (tabela) | 0x4C8500 | 0x4CA6EC | sub_48E180 +0xEA |
| passo de linha | 0x4C84F8 / 0x4C84FC | 0x4CA6E4 / 0x4CA6E8 | sub_48DF24 +0xCB / +0x1C |

Conteúdo das tabelas de spans no arquivo (iguais em estrutura, deslocadas +0x1FC0):
A = 4A3458 4A3648 4A38AC 492270 4A3B48 4A3D20 4A3F60 4A4228,
B = 4A3600 4A385D 4A385D 4A385D 4A3600 4A385D 4A385D 4A385D.

## Conferido em execução

`NFS2SEN-GL.log`: `glpoly: hook installed at 0x0049291c`, `main view buffer 0x038f4d18
(clip 0,0-640,480)` na largada, e ~900-1000 polígonos por quadro desenhados por OpenGL
(`stats:`); a cena bate com a do modo software (`NFS2_SOFTWARE_3D=1`) nas capturas.

## LOD e distância de desenho (análise 2026-11-15)
Valores em 16.16 (≈ metros). Offset de arquivo = VA − 0x400C00 nos três exes (SEN, SEN-GL, nfs2se.exe).
Os rótulos de `NFS2SE.asm` (zaps) NÃO são os VAs do `NFS2SEA.EXE` da pasta 1.4.0.

**Carros** — setup por vista: SEN 0x459FC0 (asm sub_46C820, SEA 0x46AD10, nfs2se 0x46BCDE); classifica SEN 0x45A3E0.
Profundidade < dist1 → modelo 0 (car+0x568, alto); < dist2 → 1 (+0x56C, médio); senão 2 (+0x570, baixo).
Carro do jogador sempre 0. Corte 200 m (`B8 00 00 C8 00`) ou 50 blocos. Orçamento 66/26/4 por modelo, limite 1400
→ refaz com 10/20, 5/10, 0/0 m.
- dist1 SEN: imm em 0x45A004 (15 m; split 11.25 m em 0x45A0F0). SEA/nfs2se: 25 m (nfs2se arquivo 0x6B123; split 18.75 em 0x6B143).
- A opção car detail (SEA dword_512248) não muda o LOD (só um extra do Glide).

**Pista** — vistas em asm dword_50DFA0 (passo 0xC0), init sub_446B20 (SEN 0x43551C, nfs2se 0x447BA8):
+A4 corte por polígono 500 m, +A8 raio de blocos 500 m, +AC/+B0 LOD 110/150 m (alto/médio/baixo),
+B4 orçamento 2000 polígonos (+500 histerese), +B8 42 (não mexer). Retrovisor: 150/100/40/80/250/6.
Opção view distance (sub_4465C0; SEN 0x434F60) reescreve +A8/+AC/+B0 = 500/110/150 × [1.0, 0.55, 0.4]
(split 440/60/92): imms SEN 0x434FD8 / 0x434FF2 / 0x435013, nfs2se arquivo 0x46AB7 / 0x46AD1 / 0x46AF2.
Riscos: distâncias > ~2896 m estouram o quadrado; buffer de polígonos cheio = buracos; com tudo em detalhe alto a
pista cai no balde de ordenação 9 junto com carros distantes (pode afetar o modo software).

## Projeção e widescreen Hor+ (2026-11-17, `src\horplus.c`)
O exe de software não tem projeção em float: tudo em ponto fixo, `sx = x*focalX/z + centroX`.
| o quê | VA (1.4.0) | asm zaps (`NFS2SE.asm`) | uso no Hor+ |
|---|---|---|---|
| focalX (int, 90° → 320) / focalY | `0x4CA478` / `0x4CA47C` | `dword_4DAC24` / `dword_4DAC28` | — |
| meia largura / meia altura / centro X / centro Y | `0x4CA460` / `0x4CA464` / `0x4CA470` / `0x4CA474` | `dword_4DAC0C` / `4DAC10` / `4DAC1C` / `4DAC20` | — |
| setup da projeção (FOV pela tabela de seno `0x4CAB00`, 1024/volta) | `0x491F58` (grava focalX em `0x491FEC`) | `sub_4A05C8` | `mov [focalX],eax` → `call` (×k) |
| câmera com zoom (TV) | `0x43C3C2` (grava em `0x43C3E0`) | perto de `loc_44DD72` | idem |
| guarda/restaura focal (câmera 5) | `0x43D460` / `0x43D4B1` (cópia em `0x4DEC1C..`) | `loc_44EF00` / `loc_44EF81` | nada (copia o valor já escalado) |
| corte de blocos da pista (4 cantos, passo 0x20) | `0x4363FD..0x436463` (pula → `0x436330`, desenha → `0x436463`) | `sub_447870` | `jmp` p/ teste `k*x > z` |
| corte de carros (`|x|/2 > prof.`; x `0x4E092C+ebx`, prof. `0x4E0934+ebx`) | `0x45A2A9` (sar em `0x45A2BB`) | `sub_46C820` | `call`: `k*|x|/2` |
| céu: monta anéis/tampas (lista 2D, tipos 0x15 etc.) | `0x472B00..0x473160` (raio `[0x51B870]`, limiar `R/4` em `0x472E2D`) | `sub_42DAF0` (3dfx) | — |
| céu: projeta com z constante `[0x51B868]` | `0x4732A0` → `0x449F10` (`imul [focalX]` em `0x449F31`) | — | com k < 0,75: `call` focalX·0,75/k |
| teste de retângulo 2D do céu | `0x449E50` | — | — |
| `cmp focalX, 500` (zoom) no LOD dos carros | `0x45A496` | — | — |
Leitores de focalX (projeção inline): `0x449F33`, `0x44AA27..0x44BE96` (pista, 16), `0x46F9AF`, `0x46FAC8`,
`0x471E72..0x47217D`, `0x47264F`, `0x4747CC..0x474A7C`, `0x4920CF` — todos usam o valor global, nada a mudar.

## Vértices exatos, fumaça e sombras (2026-11-17, `src\glpoly.c`)
| o quê | VA (1.4.0) | uso no DDNGL |
|---|---|---|
| registro de vértice (0x20 bytes): x, y, z câmera (+0/+4/+8), flags (+0xE), tela x/y int (+0x10/+0x14) | — | projeção exata + z |
| quad da lista de desenho (eax = item; ponteiros de registro em +0x0C..+0x18); prólogo `53 51 52 56 57 55 83 EC 50` | `0x471710` (chama o polígono em `0x4718E9`, `0x47195E`, `0x47197C`) | gancho de entrada guarda eax |
| triângulo (item; ponteiros em +0x0C..+0x14); prólogo `.. 83 EC 38` | `0x471390` (chama em `0x4714A6`) | idem |
| quad da pista subdividido (eax = 4 ponteiros; desloca cantos ±1 px, 8 vértices); prólogo `51 56 57 55 81 EC C0 00 00 00` | `0x472290` (chama em `0x472600`, `0x472893`, `0x4728B7`); subdivisão `0x471CB0` | idem |
| outros chamadores do polígono (2D: fundo dos menus / sprite) | `0x470851`, `0x492E36`, `0x492E95` | sem dados 3D |
| tabela "sombra" dos texels 0xFE (dest = T[dest]), modos 2 e 6 | `0x4CC83C` (256 bytes) | ajuste a·dest+b por quadro |
| tabela de translucidez: 256 ponteiros p/ linhas de 256 bytes (aditiva, montada em `0x46AD..`) | `[0x4CC93C]` (= `0x5189CC`) | ajuste por texel |
| spans de sprite 2D (dest += offset, src `[0x4CC944]`, colunas `[0x4CC940]`, cdecl dest, src, n): opaco/FF `0x4911E2`, remap `0x4912B9`/`0x49135B`, sombra `0x49139B`/`0x4913E3`, **translúcido `0x491431`** (fumaça; único usado pelo sprite em `0x492EEC`) | — | `0x491431` substituído |
| passo de linha do buffer | `0x4CA6E4` (640) | — |
