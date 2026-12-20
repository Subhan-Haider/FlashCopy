# Small mixed-file comparison

Run `./benchmarks/compare.ps1` in PowerShell after the Release build. The script uses an isolated temporary directory and removes its own fixtures on exit. Each trial copies a single 8 MiB file plus 256 files of 4 KiB each to a fresh directory on the same volume. The source and eight copies occupy 81 MiB of file data in total.

| Command profile | Trial 1 ms | Trial 2 ms | Trial 3 ms | Trial 4 ms | Median ms |
|---|---:|---:|---:|---:|---:|
| FlashCopy CLI --workers 4 --size-only | 259.05 | 201.08 | 171.19 | 186.62 | 193.85 |
| Windows Robocopy /MT:4 /E /R:0 /W:0 | 83.48 | 87.22 | 83.38 | 91.53 | 85.35 |

Robocopy finished faster on this machine. Both tools passed SHA-256 comparisons of every output file outside the timed region. FlashCopy's default full verification was disabled for this comparison. FlashCopy stages each output under a temporary name before publishing it.

Timing includes process startup and directory traversal. Tool order alternates. Windows caching remained enabled and hashing reads the input immediately before testing. These small, local, cache-friendly runs cannot predict sustained SSD, network or cross-device performance. Profile per-file path checks and staging costs before tuning concurrency.

## Native scanner and worker comparison

The first table above is the earlier 0.1.0 baseline. For this second experiment, compile the previous revision af25e06 and the current engine with the same MinGW Release toolchain. Place the old CLI in build-perf/baseline.exe and the new one in build-perf/flashcopy-cli.exe, or supply -Baseline and -Cli to benchmarks/regression.ps1. Run once with no switch for full comparison and once with -SizeOnly. Four workers copied a single 1 MiB file and 512 files of 4 KiB to a fresh folder on the same volume. Times include process startup. The script alternates tool order and checks SHA-256 of every result outside the timed region.

| Mode | Build | Six trials in ms | Median ms |
|---|---|---|---:|
| Byte comparison | 0.1.0 | 614.13, 635.86, 641.37, 605.16, 607.47, 849.31 | 625.00 |
| Byte comparison | Updated | 674.05, 597.84, 592.44, 602.24, 600.48, 605.20 | 601.36 |
| Size only | 0.1.0 | 384.77, 384.58, 397.30, 385.47, 422.16, 432.85 | 391.39 |
| Size only | Updated | 457.26, 351.04, 329.43, 345.01, 366.31, 471.40 | 358.68 |

All hashes matched. This small cached workload showed lower median times, with substantial overlap between runs and some slower trials. Background activity and caching were uncontrolled. These results cannot establish a general speed advantage or predict phone or sustained SSD throughput. A preliminary scanner-only revision measured 589.00 ms verified against 591.09 ms previously, so further work targeted redundant volume queries and per-parent path allocations.

The scanner uses [FindFirstFileExW](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-findfirstfileexw) with basic attributes and a large fetch hint, falling back on unsupported parameters. It enumerates each tree once for all output folders. A worker rechecks size and timestamps with [GetFileInformationByHandle](https://learn.microsoft.com/en-us/windows/win32/api/fileapi/nf-fileapi-getfileinformationbyhandle) after opening each source. A directory listing can be stale, in which case a changed file can fail safely. File stream enumeration proceeds directly and only consults volume flags if enumeration fails. Each worker starts with 64 KiB for small files and grows to 1 MiB for larger files. Comparison buffers are allocated only during verified work. Publication, stream refusal, parent checks, free space checks and verified moves remain enabled.
