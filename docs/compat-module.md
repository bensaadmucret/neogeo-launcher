# Cartridges (AES/MVS, home mode) – recompilation of all 113 sets

As of 2026-11-29, `tools/recomp_batch.py <dir> <report> --jobs 3 --seeds 1,2 --coverage 8000` as a
systemd service (`NGL_MEM_GB=11`, `MemoryMax=14G`), the user's sets (FBNeo/MAME ZIP). "Bit-exact" = the
recompiled code produces the same picture/RAM hashes as the interpreter (Musashi), also with untrained
random input (seeds 1, 2; training with seed 101). Fallback addresses keep running in the interpreter and
are learned during normal play. Groups: "Top 25" (`docs/compat-top25.md`), "protected" (M5: CMC42/CMC50,
SMA, PCM2, kof2k2, PVC, kof98, mslugx), "other".

**Result: 113 of 113 bit-exact, 100 % of cycles native; 105 without any fallback address.**

Fallbacks in the untrained random runs: ragnagrd 11, samsho5 10, magdrop3 8, twinspri 7,
mslug/mslug2/kof2001/whp 1 each. Verified (Metal Slug, Ragnagard): continuation addresses only known at
run time (`lea next(pc),a1; rts` or coroutines in object data), the same class as in the NGCD versions;
they are left to the learning translation.

kof2000 first ran into the time limit (3600 s), kof99 took 2329 s: pointers from other banks and zero
areas behind the end of the P-ROM produced routines of more than 200,000 instructions (rules in
`docs/recomp.md`, "pointers from other modules", "zero runs"). Afterwards kof2000 113 s, kof99 126 s; the
25 other games whose modules are affected by the zero-run rule (11 NGCD, 14 cartridges) were checked again:
still bit-exact.

| Game | Group | Native share | Compared with interpreter | Random input (untrained) | Time |
|---|---|---|---|---|---|
| 2020bb | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 82s |
| 3countb | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 96s |
| alpham2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 88s |
| androdun | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 81s |
| aodk | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 92s |
| aof | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 77s |
| aof2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 96s |
| aof3 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 143s |
| b2b | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 72s |
| bjourney | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 94s |
| blazstar | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 123s |
| breakers | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 143s |
| bstars | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 71s |
| bstars2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 78s |
| burningf | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 119s |
| crsword | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 81s |
| cyberlip | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 76s |
| diggerma | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 81s |
| doubledr | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 86s |
| eightman | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 74s |
| fatfursp | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 133s |
| fatfury1 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 80s |
| fatfury2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 84s |
| fatfury3 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 90s |
| fbfrenzy | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 80s |
| galaxyfg | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 95s |
| garou | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 89s |
| gowcaizr | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 125s |
| gpilots | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 85s |
| joyjoy | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 74s |
| kabukikl | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 95s |
| karnovr | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 84s |
| kizuna | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 75s |
| kof2000 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 113s |
| kof2001 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 1 fallback addresses | 147s |
| kof2002 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 159s |
| kof2003 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 392s |
| kof94 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 126s |
| kof95 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 125s |
| kof96 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 90s |
| kof97 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 157s |
| kof98 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 199s |
| kof99 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 126s |
| kotm | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 78s |
| kotm2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 92s |
| lastblad | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 163s |
| lastbld2 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 116s |
| lasthope | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 81s |
| lbowling | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 70s |
| legendos | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 83s |
| lresort | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 98s |
| magdrop2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 75s |
| magdrop3 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 8 fallback addresses | 92s |
| maglord | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 94s |
| matrim | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 98s |
| mslug | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 1 fallback addresses | 83s |
| mslug2 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 1 fallback addresses | 132s |
| mslug3 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 531s |
| mslug4 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 139s |
| mslug5 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 88s |
| mslugx | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 155s |
| mutnat | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 79s |
| nam1975 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 83s |
| ncombat | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 87s |
| ncommand | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 88s |
| neocup98 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 94s |
| ninjamas | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 80s |
| overtop | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 98s |
| pulstar | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 92s |
| ragnagrd | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 11 fallback addresses | 112s |
| rbff1a | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 91s |
| rbff2 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 116s |
| rbffspec | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 125s |
| ridhero | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 85s |
| roboarmy | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 79s |
| rotd | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 90s |
| samsh5sp | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 211s |
| samsho | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 77s |
| samsho2 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 140s |
| samsho3 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 117s |
| samsho4 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 152s |
| samsho5 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 10 fallback addresses | 212s |
| savagere | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 100s |
| sengoku | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 90s |
| sengoku2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 90s |
| sengoku3 | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 164s |
| shocktr2 | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 108s |
| socbrawl | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 75s |
| sonicwi2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 100s |
| sonicwi3 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 77s |
| spinmast | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 86s |
| ssideki | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 91s |
| ssideki2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 92s |
| ssideki3 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 94s |
| ssideki4 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 96s |
| stakwin | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 85s |
| stakwin2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 114s |
| strhoop | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 77s |
| superspy | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 77s |
| svc | protected | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 961s |
| tophuntr | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 104s |
| totc | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 78s |
| tpgolf | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 76s |
| trally | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 93s |
| turfmast | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 83s |
| twinspri | Top 25 | 100.00 | bit-exact | bit-exact (2 seeds), max. 7 fallback addresses | 116s |
| viewpoin | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 68s |
| wakuwak7 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 122s |
| wh1 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 147s |
| wh2 | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 146s |
| wh2j | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 115s |
| whp | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 1 fallback addresses | 110s |
| wjammers | other | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 82s |
