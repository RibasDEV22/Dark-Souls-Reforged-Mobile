# Build and CI Policy

**Status:** Approved. The Render contingency builder was removed because Render Free cannot run the required Android native build workload and paid Render compute was not approved. GitHub Actions remains the primary build provider.
**Applies to:** All DSRM build providers.
**Target branch:** `main`

## 1. No build on every commit

Builds must not be triggered automatically by ordinary commits, pushes, or pull
requests. Small edits, documentation changes, refactors, and incremental changes must
not consume build capacity by default.

The previous high-frequency behavior (including periods with roughly 100 builds in a
day) is explicitly not acceptable.

## 2. Intentional, manually dispatched builds

A build is started only when the project owner or an explicitly authorized collaborator
decides that a build is useful.

Supported build channels:

- **Development:** Validate a meaningful implementation change that requires an
  APK/device test.
- **Beta:** Produce a candidate for testers.
- **Release:** Produce an official distribution candidate.

The build type and source revision must be selected deliberately at dispatch time. A
commit alone is never sufficient reason to start a build.

## 3. Build provider hierarchy

- **Primary provider:** GitHub Actions remains the official, long-term DSRM build
  system when it is available and operating normally.
- **Render:** No Render builder or Render-specific build service is maintained.
  Render Free cannot run the required Android native build workload. Paid Render
  compute was not approved, so no Render service should be created for this purpose.
- A future alternative provider must be evaluated separately and must preserve the
  manual-only build policy.

## 4. Duplicate and concurrency control

- Avoid starting a second build when an equivalent build is already running.
- Do not automatically queue a build for every small subsequent commit.
- A new build must use an explicitly selected source revision: the intended `main`
  snapshot or a full 40-character commit SHA.
- Failed builds may be retried manually after reviewing the failure; failures must
  not create automatic retry loops.

## 5. Artifact handling

- Build outputs must be exported to a persistent artifact destination before temporary
  workers are stopped.
- Logs and build metadata must identify the build type and exact source commit.
- Verify artifact checksums and review build outputs before publishing or distributing
  an APK.

## 6. Build infrastructure isolation

- Build-only tooling must remain outside Android application source sets, CMake
  targets, app asset directories, and APK inputs.
- Never copy CI scripts, credentials, provider configuration, or dispatch tooling into
  Android assets, JNI libraries, resources, or distributable APKs.
- No provider API key, GitHub token, or other credential may be committed to the
  repository or baked into a build image.

## 7. GitHub Actions implementation requirements

When the GitHub Actions pipeline is next updated:

1. Remove or disable push, pull-request, and schedule triggers that cause routine APK
   builds.
2. Expose an explicit manual trigger (`workflow_dispatch`).
3. Provide a controlled build-type input: `development`, `beta`, or `release`.
4. Add concurrency protection to prevent accidental duplicate builds.
5. Preserve the existing Android build environment, validation, and APK integrity
   checks unless a separately reviewed change is required.
6. Keep the same manual-only policy when GitHub Actions resumes. Do not restore
   build-on-every-push behavior.

## 8. Deferred work

- GitHub Actions workflow triggers have not been changed as part of this work. The
  existing workflow is left untouched; its manual-only policy cleanup remains a
  separate task for when the primary pipeline can be safely updated.
- Any future contingency builder must be separately approved, compatible with the
  selected service plan, and documented before use.

---

This policy supersedes any previous expectation that every commit should produce an
APK.
