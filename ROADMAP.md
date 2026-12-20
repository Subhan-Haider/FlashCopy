# FlashCopy release gates
1. Establish a repeatable MinGW x64 build, research Windows copy and volume semantics, and agree on a callback contract.
2. Exercise the standalone engine against disposable directory trees. Require verified publication before deletion. Test collisions, aliases and interruption.
3. Measure worker counts against the same datasets and verification settings. Gate custom IOCP, direct I/O and hardware tuning on reproducible gains.
4. Integrate the Win32 shell, live samples, queue, job history and benchmark. Keep blocking disk activity off the message pump. Validate accessibility and DPI on real displays.
5. Extend recovery with file identity checkpoints. Require a fresh comparison before applying saved work. Add preview and filters before two-way reconciliation.
6. Inventory devices read-only. Gate migration on offline VHD fixtures, snapshot consistency, encryption detection, target identity checks, boot tests and independent review. Never test destructive code against physical user disks.
7. Gate stable release on fault injection, independent QA across filesystems, installer tests, signed binaries and published benchmark methodology.
