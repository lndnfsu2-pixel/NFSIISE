# NFS2SEA.EXE memory map for glidedash (camera, car, gauges, race state)

Static analysis only. The game was not run. NFS2SEN = software exe (has the dash code). NFS2SEA = 3dfx exe.
Method: `llvm-objdump` of both exes (with section VirtualSize patched, because the Watcom PE has VirtualSize=0),
then the instruction text was normalized (every 0x4xxxxx/0x5xxxxx immediate replaced by `A`). Each SEN instruction
that touches a global was matched to SEA with a unique ±10 (or ±7/5/3) instruction window. Scripts and listings are in the
scratchpad (`norm.pl`, `map.pl`, `rmap.pl`, `match.pl`, `sen.txt`, `sea.txt`).

## PE facts (NFS2SEA.EXE)
- ImageBase **0x00400000**, DllCharacteristics **0x0000** (no DYNAMICBASE, no NX). Characteristics 0x0182 (relocs NOT stripped,
  `.reloc` present), but an EXE without DYNAMICBASE always loads at its preferred base. **All addresses below are fixed VAs.**
- Sections: AUTO (code) VA 0x401000; .idata 0x4C4000; DGROUP 0x4C6000; **.bss 0x4E3000..0x5B8600** (most game state).
- In the region 0x4DD2E8..0x4DD350 (SEN), SEA = SEN + **0x32CF0**. This offset is **not** constant everywhere
  (e.g. 0x4DD17C → 0x50FE2C is +0x32CB0; the camera array is +0x10AA8). Use only the addresses listed here.

---

## 1. Camera mode (in-car / bumper view)

| | NFS2SEN | NFS2SEA |
|---|---|---|
| Camera/view array base (stride **0x110**, index = viewport 0/1) | 0x4C2FE8 | **0x4D3A90** |
| `+0x00` u32: car pointer of the car being viewed | [0x4C2FE8] | **[0x4D3A90]** |
| `+0x08` **int8 camera mode** | byte [0x4C2FF0] | **byte [0x4D3A98]** |
| "effective mode" function `int GetCamMode(int view)` | 0x438180 | **0x449B70** |
| camera cycle function (key C) | 0x437E30 | 0x4497F0 |
| next-mode tables (code, 13 bytes each) | 0x437D64 / 0x437D71 | 0x449724 / 0x449731 (same bytes) |
| runtime copies of the tables | 0x4DC9F9 / 0x4DC9EC | 0x50F6A9 / 0x50F69C |
| last chase view (1..3) saved (1 player) | 0x4DD110 | 0x50FDC0 |
| look-back key held, per view (control 0x17) | 0x4DD9A8[v] | **0x510698[v]** (int32) |

Mode values (int8):
- **0 = cockpit with dashboard** (SEN only). Cycle table: 0→1→2→3→0 (normal), so C cycles 4 views on SEN for cars with a dash.
- **1 = bumper/hood view, attached to the car.** The camera update (SEN 0x43824D / 0x438382) treats 0 and 1 the same and skips
  the chase-smoothing call 0x438820 for both. That makes 1 the attached in-car camera.
- 2, 3 = chase views (near/far). 4..7 = special cycle (helicopter/TV-type views, used with the second table). 9 = override
  returned by GetCamMode (see below). 0xB/0xC = split-screen/copy states.
- **SEA never uses mode 0.** The SEA cycle function has an extra **unconditional** "if mode==0, advance" (0x449985), and it resets
  overflow (≥9) or mode 0xC to **1** instead of 0. So on the 3dfx exe C cycles **1 (bumper) → 2 → 3 → 1**.
  **"In-car view active" on SEA = `(int8)[0x4D3A98] == 1`.**
- GetCamMode(v) returns 9 instead of the stored mode when: (mode==0 && look-back[v]) or car[+0x17C] > 0 or car[+0x2E8] != 0, and
  **on SEA only, also when [0x53ECF8] != 0** (the in-race pause menu is open, see §4).

Suggested proxy test:
```c
int8_t mode = *(int8_t*)0x4D3A98;  uint8_t *car = *(uint8_t**)0x4D3A90;
bool incar = mode == 1 && car && *(int32_t*)(car+0x17C) <= 0 && *(int32_t*)(car+0x2E8) == 0
             && *(int32_t*)0x510698 == 0 /* look-back */ && *(int32_t*)0x53ECF8 == 0 /* pause menu */;
```
(SEN gates the dash the same way: 0x4457AC `GetCamMode(0)==0 && [0x4DD9A8]==0` → `dashOn [0x4DD170]=1`; that flag does not exist in SEA.)

Confidence: **high** for the address/offsets and "SEA bumper = 1". Medium for the names of modes 2..7 and of car+0x17C/+0x2E8
(probably crash/reset states; the code only shows that they force mode 9).

Evidence (GetCamMode, identical except for the SEA pause-menu check):
```
SEN 438180                                   SEA 449B70
 mov ebx,[edx+0x4c2fe8]                       mov ebx,[edx+0x4d3a90]
 cmp byte ptr [edx+0x4c2ff0],0                cmp byte ptr [edx+0x4d3a98],0
 jne ..; cmp [4*eax+0x4dd9a8],0; jne ret9     jne ..; cmp [4*eax+0x510698],0; jne ret9
 cmp [ebx+0x17c],0; jle ..                    cmp [ebx+0x17c],0; jle ..
 ret9: mov eax,9                              ret9: mov eax,9
 cmp [ebx+0x2e8],0; jne ret9                  cmp [ebx+0x2e8],0; jne ret9
                                              cmp [0x53ecf8],0; jne ret9        <-- SEA only
 mov eax,[eax+0x4c2fed]; sar eax,0x18         mov eax,[eax+0x4d3a95]; sar eax,0x18
```
Cycle function, SEN 0x437F50.. vs SEA 0x449911..:
```
SEN: cmp byte [eax+0x4c2ff0],0xc / jne / xor cl,cl / mov [..],cl      (reset to 0)
SEA: cmp byte [eax+0x4d3a98],0xc / jne / mov byte [eax+0x4d3a98],0x1  (reset to 1)
SEN 437FAD: mode==0 && call 46F080()==0 -> advance;  437FD0: mode==0 && carspec[0]>=12 -> advance
SEA 44996C: mode==0 && call 428880()==0 -> advance;  44998F: mode==0 -> advance  (UNCONDITIONAL, new)
SEA 4499A9: mode==0 && [ebx+0x21c]->[0]>=12 -> advance
```
Tables (both exes): `01 02 03 00 05 06 07 00 00 00 00 00 06` / `01 02 03 04 05 06 07 01 04 04 04 04 04`.

---

## 2. Player car, mapped to DSHnn.QFS

SEN loader 0x463F40 (`%sdsh%02d.qfs` at 0x4BB7F0):
```
463f4a cmp [0x4dd2e8],1 ; je ret          ; split-screen -> no dash
463f53 mov esi,[0x4dd2ec] ; shl esi,6
463f5c mov esi,[esi+0x4dd350]             ; nn = car model id
463f62 cmp esi,0xc ; jl load              ; only models 0..11 have DSHnn
463f72 push esi ; push [0x4de57c](path) ; push 0x4bb7f0 ; sprintf
```
**nn = car model id**, with no lookup table. Valid if 0 ≤ nn < 12. FZR 2000 and other bonus cars are ≥ 12 (no dash).

| | NFS2SEN | NFS2SEA | type |
|---|---|---|---|
| local player slot (0/1; set by the network/serial setup) | [0x4DD2EC] | **[0x50FFDC]** | int32 |
| per-player config array, stride 0x40; **+0x10 = car model** | [0x4DD350 + 0x40*slot] | **[0x510040 + 0x40*[0x50FFDC]]** | int32 |
| per-player +0x1C (palette/colour, passed to 0x46B960 at load) | 0x4DD35C | 0x51004C | int32 |
| game mode: ==1 split-screen (no dash, mode 0 skipped); >1 network | [0x4DD2E8] | **[0x50FFD8]** | int32 |
| dash car index made at race start (= model if <12 and not split-screen, else **-1**) | [0x4DD17C] | **[0x50FE2C]** | int32 |
| player car pointer table | [0x4DCDE8 + 4*i] | [0x50FAD8 + 4*i] | ptr |
| car → spec ptr; spec[0] = model id | car+0x21C | car+0x21C | ptr |

SEA still runs the race-init code that fills [0x50FE2C] (0x457B7F..0x457B96 and 0x457C46/0x457D8A), so **[0x50FE2C] can be read
directly as nn** (−1 = no dash). The fallback is `[0x510040 + 64*[0x50FFDC]]`.
Evidence (SEN 0x4462FF ↔ SEA 0x457B7F, ±10 match):
```
SEN 4462ff mov eax,[0x4dd2ec]; shl eax,6; mov ecx,[eax+0x4dd350]; cmp ecx,0xc; jge ..; mov [0x4dd17c],ecx; mov esi,[0x4dd2e8]; cmp esi,1
SEA 457b7f mov eax,[0x50ffdc]; shl eax,6; mov ecx,[eax+0x510040]; cmp ecx,0xc; jge ..; mov [0x50fe2c],ecx; mov esi,[0x50ffd8]; cmp esi,1
```
More than 60 other uses of 0x4DD2EC/0x4DD2E8 matched 0x50FFDC/0x50FFD8 uniquely (e.g. SEN 414852 `imul edx,[0x4dd2ec],0x684` ↔
SEA 4147F2 `imul edx,[0x50ffdc],0x684`). Confidence: **high**.

Special dash layouts by model (SEN draw code): model **4** = digital dash (`dig0..9`, `digN/R/C`, tach bar; sprites `dig%d`), model **7** loads `ext0/ext1`,
model **2** has extra handling, model **5** loads a different palette path. Sprite names: `dash`, `mirr`, wheel frames from table 0x4621D0
(`04cw 12cw 18cw 27cw 38cw 04cc 12cc 18cc 27cc 38cc 00cc`), `bit1`, `bit2`, `mapp`, `mir1`, `tach`, …

---

## 3. Steering, speed, RPM, gear (car struct; the offsets are identical in SEA)

SEN 0x4457A0 (per-frame, only when the dash is on) calls `GetDashInputs(car)` 0x440120 and `GetRpmLimits(car)` 0x43FA80.
SEA keeps both functions with identical code: **0x451AE0** (normalized ±30 match) and **0x451440** (31 bytes identical).
So the car offsets are the same in SEA. Car pointer = `[0x4D3A90]` (viewed car) or `[0x50FAD8]`.

| value | car field | type / units | dash use (SEN) |
|---|---|---|---|
| **engine RPM** | car+0x2F0 | int32, plain rpm | tach needle: `i=(rpm*65)>>16` (≈ rpm/1008), frac = low 16 bits; **i ≥ 10 → max point**. So 11 calibration points at 0,1000,…,10000 rpm |
| **speed** | car+0x2B8 | int32 16.16 fixed, **m/s** (can be negative in reverse; dash clamps <0 to 0) | speedo needle: `v=(speed*0x1EB8)>>16` (×0.12 → one step per 8.333 m/s = 30 km/h ≈ 18.64 mph); **i ≥ 15 → max point** (16 points, 0..450 km/h). Digital readout: speed×[0x4DD124] (0x23CA5 = 2.2369 mph, 0x39999 = 3.6 km/h) |
| **steering** | car+0x2E4 | int32, signed | wheel frame (SEN 0x463AC0): a=|s|; a<3 → `00cc`; <10 → `04`; <40 → `12`; <60 → `18`; <90 → `27`; else `38`. Suffix `cw` if s>0, `cc` if s<0, **swapped when [0x4DD30C] (SEA [0x50FFFC]) ≠ 0** (likely mirrored-track flag) |
| **gear** | byte car+0x2DA | uint8: 0=R, 1=N, 2..7=1st..6th (string "RN123456" at 0x4C6D2C) | digital dash gear char |
| max/limit RPM | (car+0x2EC)→+0xF0 | int32 rpm | digital tach bar full-scale (`bar = rpm*range/max`, clamped) |
| redline (probably) | (car+0x2EC)→+0xF4 | int32 rpm | other HUD use |
| other | car+0x2AC, car+0x2A4 | int32 | zeroed if |speed|<1.0 (and +0x2A4 if <5.0 and byte car+0x2D7<0x80) |

Needle geometry comes from the DSHnn.QFS file, not from the exe. SEN 0x464030 finds the `dash` FSH entry and walks its attachment chain
(dword: low byte = type, bits 8..31 = offset to next) to the block of type **0x7C** (`|`). Its data (+8) is int32 pairs:
- tach: `data[0..1]` = pivot (x,y), then **11 points** (x,y) for 0..10 (×1000 rpm).
- speedo at `data+0x60`: pivot (x,y) + **16 points** for 0..15 (×30 km/h).
- angle_i = atan2(-(y_i-cy), x_i-cx) in 1024-per-turn units. Needle length = distance pivot→point0. The needle is drawn from the pivot at the
  angle interpolated linearly between points i and i+1 by the 16-bit fraction. Needle colours per model: 6 bytes at SEN 0x4C6C50 + 6*model
  (two RGB triples), e.g. model 1: `35 a5 b7 0c 57 6a`.
- Model 4 (digital) uses this block as rectangles instead.

Confidence: offsets **high** (identical code in both exes). Units: rpm high; m/s high (from the mph/km/h factors); steering range medium
(only the thresholds are known; frames saturate at |s| ≥ 90).

---

## 4. Race state (pause menu / paused)

| | NFS2SEN | NFS2SEA | meaning |
|---|---|---|---|
| **in-race pause menu open** | [0x4FD568] | **[0x53ECF8]** | set to 1 together with "paused" when the pause controls (6/7) are pressed (SEN 0x45D4B0 ↔ SEA 0x4706EA); cleared by menu choice 1 = continue (SEN 0x45D580 ↔ SEA 0x4707BF). SEA GetCamMode returns 9 while it is set |
| paused / simulation frozen | [0x4C6B0C] | **[0x4D7498]** | 1 while paused; the per-frame update returns early if set (SEN 0x448749 ↔ SEA 0x45A009) |
| other pause/sync state (network?) | [0x4FD56C] | [0x53ECFC] | toggled from 0x4DEDD0 (network/serial state); low confidence |
| pause-menu selection pending | [0x4FD560]/[0x4FD564] | [0x53ECF0]/[0x53ECF4] | set by menu choices 2/3 (restart/other) |

Evidence (reverse match SEA→SEN, ±3..10 windows):
```
SEA 4706ea mov [0x4d7498],ebp ; 4706f0 mov [0x53ecf8],ebp   <->  SEN 45d4b0 mov [0x4c6b0c],ebp ; 45d4b6 mov [0x4fd568],ebp
SEA 4707bf mov [0x4d7498],ebx ; 4707c5 mov [0x53ecf8],ebx   <->  SEN 45d580 / 45d586 (menu result 1 = continue)
SEA 459feb cmp [0x53ecf8],0 ; cmp [0x53ecfc],0 ; cmp [0x4d7498],0  <->  SEN 44872b/448734/448749
```
No separate "replay" flag was found on the dash path. Car+0x2E8 ≠ 0 / car+0x17C > 0 force camera 9 and also hide the dash in SEN.
Treat them as "do not draw". Show the dash when `mode==1 && !lookback && !pauseMenu && car[0x17C]<=0 && car[0x2E8]==0 && nn in 0..11`.
Confidence: medium-high for the pause-menu flag; medium for "paused".
