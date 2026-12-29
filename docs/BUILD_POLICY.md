# Build and CI Policy

**Status:** Policy approved; implementation pending.
**Applies to:** Every DSRM build provider, including GitHub Actions and any temporary external builder such as Render.
**Target branch:** `main`

## 1. No build on every commit

Builds must not be triggered automatically by ordinary commits, pushes, or pull requests. Small edits, documentation changes, refactors, and incremental changes must not consume build capacity by default.

The previous high-frequency behavior (including periods with roughly 100 builds in a day) is explicitly not acceptable.

## 2. Intentional, manually dispatched builds

A build is started only when the project owner or an explicitly authorized collaborator decides that a build is useful.

Supported build channels:

- **Development:** Validate a meaningful implementation change that requires an APK/device test.
- **Beta:** Produce a candidate for testers.
- **Release:** Produce an official distribution artifact.

The build type should be selected deliberately at dispatch time. A commit alone is never sufficient reason to start a build.

## 3. Build providers

- **Temporary phase:** Render may be used as an on-demand build worker while GitHub Actions is unavailable.
- **Long-term provider:** GitHub Actions remains the intended build system when service is available again.
- The same trigger policy must be applied to both providers. Returning to GitHub Actions must not restore build-on-every-push behavior.

## 4. Duplicate and concurrency control

- Avoid starting a second build when an equivalent build is already running.
- Do not automatically queue a build for every small subsequent commit.
- A new build should use an explicitly selected source revision, preferably the intended `main` HEAD or a specific commit SHA.
- Failed builds may be retried manually after reviewing the failure; failures must not create automatic retry loops.

## 5. Artifact handling

Build outputs must be exported to a persistent artifact destination before temporary workers are stopped. Logs and build metadata should identify the build type and source commit.

## 6. Implementation requirements

When CI configuration is next updated:

1. Remove or disable push, pull-request, and schedule triggers that cause routine APK builds.
2. Expose an explicit manual trigger (for GitHub Actions, `workflow_dispatch`).
3. Provide a controlled build-type input: `development`, `beta`, or `release`.
4. Add concurrency protection to prevent accidental duplicate builds.
5. Preserve the existing Android build environment, validation, and APK integrity checks unless a separately reviewed change is required.
6. Apply equivalent behavior to the temporary Render worker.

## 7. Deferred implementation

This document records the agreed policy only. **Do not modify the current workflow or introduce CI behavior changes as part of this documentation commit.** Implementation is intentionally deferred until GitHub Actions is available again. Until then, any temporary Render build must be explicitly requested and manually started.

---

This policy supersedes any previous expectation that every commit should produce an APK.
