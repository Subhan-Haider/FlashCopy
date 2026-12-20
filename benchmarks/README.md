# Small mixed-file comparison

Run `./benchmarks/compare.ps1` in PowerShell after the Release build. The script uses an isolated temporary directory and removes its own fixtures on exit. Each trial copies a single 8 MiB file plus 256 files of 4 KiB each to a fresh directory on the same volume. The source and eight copies occupy 81 MiB of file data in total.

| Command profile | Trial 1 ms | Trial 2 ms | Trial 3 ms | Trial 4 ms | Median ms |
|---|---:|---:|---:|---:|---:|
| FlashCopy CLI --workers 4 --size-only | 259.05 | 201.08 | 171.19 | 186.62 | 193.85 |
| Windows Robocopy /MT:4 /E /R:0 /W:0 | 83.48 | 87.22 | 83.38 | 91.53 | 85.35 |

Robocopy finished faster on this machine. Both tools passed SHA-256 comparisons of every output file outside the timed region. FlashCopy's default full verification was disabled for this comparison. FlashCopy stages each output under a temporary name before publishing it.

Timing includes process startup and directory traversal. Tool order alternates. Windows caching remained enabled and hashing reads the input immediately before testing. These small, local, cache-friendly runs cannot predict sustained SSD, network or cross-device performance. Profile per-file path checks and staging costs before tuning concurrency.
