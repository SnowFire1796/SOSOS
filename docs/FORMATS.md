# SOSOS Executable and Package Formats

## Goals

The `.sos` extension identifies native SOSOS artifacts, but two distinct artifact types are required:

1. **SOS Executable:** a loadable native program image.
2. **SOS Package:** an installable container that may include one or more executables, shared libraries, resources, metadata, and permission requests.

The extension alone does not determine the artifact type. A magic value and versioned header do.

## Executable format

The executable format must define:
- Magic bytes and format version.
- Target architecture and ABI version.
- Entry point and loadable segments.
- Segment permissions (read/write/execute).
- Alignment and relocation model.
- Optional debug and symbol metadata.
- Integrity metadata and optional signature.

The loader must validate every offset, length, alignment, segment overlap, architecture field, and entry point before mapping memory. Writable and executable mappings must not be combined by default.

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
