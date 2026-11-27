# SOSOS Release Channels

SOSOS uses four release channels: Nightly, Alpha, Beta, and Stable.

## Nightly

Purpose: continuous integration and early developer testing.

- Built from recent mainline changes.
- May contain incomplete features and breaking changes.
- Must be clearly marked as experimental.
- Artifacts should include commit identity and build metadata.
- No compatibility or data-preservation guarantee.

## Alpha

Purpose: test major subsystems while interfaces and behavior are still changing.

- Core boot and kernel milestones must be reproducible.
- Known defects and unsupported hardware must be documented.
- Breaking changes are expected.
- Suitable primarily for developers and testers.

## Beta

Purpose: feature-complete candidate for broader testing.

- Release scope and supported hardware must be documented.
- Installation, upgrade, recovery, and rollback paths must be tested.
- No known release-blocking security or data-loss defects.
- Compatibility claims must be backed by automated tests.
- Changes should focus on stabilization rather than adding major features.

## Stable

Purpose: supported release for general use.

- Reproducible release build and signed artifacts.
- Tested installation, upgrade, recovery, and rollback.
- Security review of privileged components and package/update paths.
- Published hardware and compatibility matrix.
- Release notes, known issues, and support policy.
- Regression suite passes for all supported release targets.

## Versioning

Use semantic versioning for user-visible platform releases where appropriate: MAJOR.MINOR.PATCH. Build metadata must additionally record the source commit, toolchain versions, target architecture, and build configuration.

## Promotion

Promotion is evidence-based, not calendar-based. A Nightly build does not become Alpha, Beta, or Stable solely because it is old enough. Each promotion requires the corresponding exit criteria and test evidence.

## Artifact integrity

Release artifacts should be checksummed and signed when signing infrastructure is ready. Signing keys must be protected; key rotation, revocation, and recovery procedures must be documented before Stable distribution.
