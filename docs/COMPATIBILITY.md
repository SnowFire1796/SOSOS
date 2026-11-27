# SOSOS Compatibility Strategy

Compatibility is a collection of separately scoped user-space environments. SOSOS remains an independent operating system and does not load or depend on a Linux or Windows kernel.

## Compatibility matrix

| Target | Mechanism | Important requirements |
|---|---|---|
| Native `.sos` | Native loader/runtime | SOS ABI, executable and package validation |
| POSIX applications | POSIX API/runtime | Process, file, signal, thread, and socket semantics |
| Linux ELF | ELF loader plus Linux ABI layer | Linux syscall behavior, dynamic linker, libraries, signals, threading |
| `.deb` | Debian archive/package reader | Safe extraction, metadata translation, dependency mapping |
| `.sh` | SOSOS shell interpreter | Shell language and command utilities |
| DOS executables | DOS compatibility environment | DOS process, filesystem, and interrupt/API behavior |
| `.bat` / `.cmd` | Batch interpreter | Command language and selected Windows command semantics |
| Windows `.exe` | PE loader and Win32 compatibility services | PE/COFF, Win32 APIs, libraries, process and graphics semantics |

## Important distinctions

- ELF is a binary container format; Linux application compatibility additionally requires Linux ABI behavior.
- DEB is a package format, not an executable format. Installing a DEB does not guarantee its programs can run.
- SH, BAT, and CMD are scripts interpreted by compatible shells; changing a file extension does not make a script executable.
- Windows applications generally use PE/COFF and Win32 APIs. Running them requires much more than loading the executable image.
- DOS compatibility may be implemented as a virtualized or emulated environment and must be isolated from the host.

## Implementation order

1. Native SOS executable and package support.
2. SOSOS shell and script execution.
3. POSIX subset and shared-library model.
4. ELF loader and a documented Linux syscall subset.
5. DEB archive parsing and dependency translation.
6. DOS environment and executable support.
7. BAT/CMD interpreter.
8. PE loader and Win32 compatibility services.

The order may be adjusted based on test coverage and available implementation resources, but compatibility must not delay a secure native system.

## Security boundary

Every compatibility runtime is untrusted user-space code from the kernel's perspective. It must use SOSOS capabilities and cannot obtain broader authority merely by emulating another operating system's permission model.

## Support claims

Each runtime must publish:
- Supported architecture and binary variants.
- Implemented APIs, syscalls, and commands.
- Known incompatibilities.
- Required libraries and redistributable components.
- Automated test results and known security limitations.

“Supports Linux apps” or “supports Windows apps” must not be claimed without a tested compatibility matrix.
