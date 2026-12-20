# FlashCopy 0.1.0

Unsigned Windows x64 engineering preview. See [installation and data protection](INSTALL.md), [research](RESEARCH.md), [measurements](benchmarks/README.md) and [release gates](ROADMAP.md).

## Build

Use a Windows x64 MinGW-w64 UCRT toolchain with POSIX threads, CMake and Ninja. Tested locally with GCC 16.2.0. Run from the repository root in PowerShell.

```powershell
cmake -G Ninja -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
pwsh -File installer/package.ps1
```

The desktop application uses native Win32 controls, COM folder pickers and GDI. app.cpp owns the message loop, job queue and sample history. A background thread runs each job. engine.cpp builds an in-memory work list and reuses 1 MiB buffers per worker for buffered Win32 I/O. Automatic selection uses two workers for average file sizes of 4 MiB or more and four otherwise. File handles prevent ordinary concurrent writers during transfer. Verification precedes same-directory publication by handle. Each file is independent. There is no transaction across a tree.

The CLI and GUI link the same static library. preview.cpp runs its planning path without creating output. storage.cpp issues read-only queries. benchmark.cpp creates a unique scratch file. profiles.h validates a bounded versioned form before loading it. CI runs engine, preview and hidden-window tests on Windows.

## Release status

The initial build supports one-way update, saved forms, interactive transfers, monitoring, local history, drive inventory, sequential tests and optional Explorer integration. The benchmark covers a small dataset on one machine. No sustained SSD performance claim is warranted.

Not implemented in this build are block cloning, boot migration, VSS snapshots, partition editing, full metadata preservation, persistent recovery, failed-only retries, scheduled or bidirectional sync, mirroring, filters, IOCP, hardware-adaptive tuning, random I/O benchmarks, tray integration, signed updates and ARM64 packaging. No raw disk writes are exposed. Separate engineering and independent disposable-disk validation are required before adding migration.

Before a stable release, retest at scale on NTFS, exFAT, ReFS, USB and network shares. Inject disconnects, full disks, process termination, permission failures, corrupted reads and concurrent path substitutions. Exercise long paths, screen readers, keyboard navigation, scaling, Explorer commands, MSI upgrade and removal in clean VMs. Compare sustained throughput and memory under equivalent verification settings. Current fixtures only cover a subset.

## License

FlashCopy is licensed under the [GNU General Public License, version 3 only](LICENSE) (`GPL-3.0-only`).
