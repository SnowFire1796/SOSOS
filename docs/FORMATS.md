# SOSOS Executable and Package Formats

## Goals

The `.sos` extension identifies native SOSOS artifacts, but two distinct artifact types are required:

1. **SOS Executable:** a loadable native program image.
2. **SOS Package:** an installable container that may include one or more executables, shared libraries, resources, metadata, and permission requests.

The extension alone does not determine the artifact type. A magic value and versioned header do.

## Executable format

The long-term executable format should define:
- Magic bytes and format version.
- Target architecture and ABI version.
- Entry point and loadable segments.
- Segment permissions (read/write/execute).
- Alignment and relocation model.
- Optional debug and symbol metadata.
- Integrity metadata and optional signature.

The loader must validate every offset, length, alignment, segment overlap, architecture field, and entry point before mapping memory. Writable and executable mappings must not be combined by default. The current v1 subset and its deliberate omissions are specified below.

## Current native .sos executable prototype (format v1)

The first loader implementation uses a deliberately small, fixed-layout x86-64 executable format. This is a native executable image, not a package container. The package format remains a separate future design.

The 64-byte header is little-endian and packed:

| Offset | Size | Field | Required value / meaning |
|---:|---:|---|---|
| 0 | 8 | Magic | `SOSOS\0\0\0` |
| 8 | 2 | Format version | 1 |
| 10 | 2 | Header size | 64 |
| 12 | 2 | Machine | 0x003E (x86-64) |
| 14 | 2 | Flags | 0; all other flag bits are rejected |
| 16 | 4 | ABI version | 1 |
| 20 | 4 | Image size | Exact byte size of the supplied image |
| 24 | 4 | Entry offset | Offset inside the text segment |
| 28 | 4 | Text offset | File offset of mandatory executable bytes |
| 32 | 4 | Text size | 1–65536 bytes |
| 36 | 4 | Read-only data offset | Zero when the segment is empty |
| 40 | 4 | Read-only data size | 0–32768 bytes |
| 44 | 4 | Data offset | Zero when the segment is empty |
| 48 | 4 | Initialized data size | 0–32768 bytes |
| 52 | 4 | BSS size | Zero-filled bytes following initialized data |
| 56 | 2 | Stack pages | 1–4 pages |
| 58 | 6 | Reserved | Must be zero |

The complete image is limited to 65536 bytes. File-backed segment ranges must be inside the image, start after the header, and never overlap. The sum of initialized data and BSS is limited to 32768 bytes. The entry offset must fall inside the text segment. Empty optional segments require both offset and size to be zero. Unsupported architecture, ABI, flags, malformed ranges, overlap, and nonzero reserved bytes are rejected before creating a process.

The current loader uses fixed virtual regions in the existing 64–65 GiB user window: text at 0x1000000000, read-only data at 0x1001000000, writable data/BSS at 0x1002000000, and a downward-growing stack ending at 0x1040000000. Text is mapped read-only/executable; read-only data is read-only/NX; data, BSS, and stack are writable/NX. Pages are zero-filled before file data is copied. The loader therefore enforces W^X and does not create a writable-executable page.

At process entry, RSP is 16-byte aligned and points to the conventional initial stack sequence: argc, argv pointers and NULL, envp pointers and NULL, then a minimal auxiliary vector containing AT_PAGESZ (6, 4096) and AT_NULL (0, 0). Argument and environment strings are copied into the user stack. The current process-spawn syscall accepts at most eight arguments and eight environment entries, with each string limited to 127 bytes plus its terminator.

This v1 format is intentionally **not relocatable**: it has no program-header table, relocation records, PIE, dynamic linker, shared-library loading, symbol resolution, debug sections, package manifest, integrity hash, or signature. It targets x86-64 only and currently loads from an in-memory image supplied by the caller; a filesystem-backed executable service is not yet present. The format and ABI remain experimental and may change before a compatibility commitment.

## Package format

A package contains:
- Package header and version.
- Manifest.
- One or more executable or library payloads.
- Resources and application metadata.
- Dependency declarations.
- Requested permissions.
- Integrity hashes and optional publisher signature.

Example manifest (illustrative schema, not a finalized binary specification):

```json
{
  "format": "sos-package",
  "format_version": 1,
  "name": "example",
  "version": "1.0.0",
  "architectures": ["x86_64"],
  "entry": "bin/example",
  "dependencies": [],
  "permissions": ["filesystem.read"]
}
```

The final specification must define canonical encoding, duplicate-field behavior, path normalization, compression limits, signature coverage, and safe extraction rules. Package extraction must prevent path traversal, symlink escapes, decompression bombs, and overwrite of protected system files.

## Independent and shared-library applications

Both models are supported:
- Self-contained applications bundle the libraries they are permitted to redistribute.
- Shared-library applications declare ABI-versioned dependencies resolved by the package manager.

The loader must not search arbitrary writable directories for privileged libraries. Library resolution and update compatibility must be deterministic.

## Script files

Shell scripts are interpreted by an SOSOS shell; they are not native machine-code executables. The script format should define encoding, interpreter selection, permissions, and execution policy. Script execution must obey the same capability policy as native programs.

## Signing and trust

Hashes detect corruption; signatures establish that an artifact was signed by a key trusted under local policy. The system must distinguish publisher identity, integrity, and authorization. A valid signature must not bypass sandbox or permission checks.

## Versioning

Format versions and application ABI versions are separate. Breaking changes require a new format or ABI version and a documented migration path. The loader must reject unsupported versions safely.
