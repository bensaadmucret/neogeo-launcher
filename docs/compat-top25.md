# Top 25 cartridges (AES/MVS, home mode) – recompilation

As of 2026-11-29, `tools/recomp_batch.py build/top25 ... --seeds 1,2 --coverage 8000` (the user's sets,
FBNeo/MAME ZIP). "Bit-exact" = the recompiled code produces the same picture/RAM hashes as the interpreter,
also with untrained random input. Fallback addresses keep running in the interpreter and are learned during
normal play.

| Game | Native share | Compared with interpreter | Random input (untrained) | Time |
|---|---|---|---|---|
| aof3 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 143s |
| blazstar | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 204s |
| breakers | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 143s |
| fatfursp | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 133s |
| fatfury3 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 124s |
| kof94 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 126s |
| kof95 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 125s |
| kof96 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 90s |
| kof97 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 157s |
| lastblad | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 163s |
| lastbld2 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 131s |
| magdrop3 | 100.00 | bit-exact | bit-exact (2 seeds), max. 8 fallback addresses | 92s |
| mslug | 100.00 | bit-exact | bit-exact (2 seeds), max. 1 fallback addresses | 83s |
| mslug2 | 100.00 | bit-exact | bit-exact (2 seeds), max. 1 fallback addresses | 132s |
| ninjamas | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 261s |
| pulstar | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 92s |
| rbff1a | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 102s |
| rbff2 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 116s |
| rbffspec | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 125s |
| samsho | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 98s |
| samsho2 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 140s |
| samsho3 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 117s |
| samsho4 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 152s |
| shocktr2 | 100.00 | bit-exact | bit-exact (2 seeds), max. 0 fallback addresses | 126s |
| twinspri | 100.00 | bit-exact | bit-exact (2 seeds), max. 7 fallback addresses | 116s |
