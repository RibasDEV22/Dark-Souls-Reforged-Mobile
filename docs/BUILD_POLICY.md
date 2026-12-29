# Build and CI Policy

**Status:** Build policy approved. The Render contingency builder was removed because it requires paid compute and is incompatible with the project owner's Render Free plan. The GitHub Actions trigger cleanup remains deferred.
**Applies to:** Every DSRM build provider, including GitHub Actions and the temporary
Render contingency builder.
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

## 3. Build provider hierarchy and Render restriction

- **Primary provider:** GitHub Actions remains the official, long-term DSRM build
  system when it is available and operating normally.
- **Contingency provider:** No Render builder is maintained. Render Free cannot run the required native Android build workload, and paid Render compute was not approved.

- Render must not become a routine second CI system, a parallel build farm, or a
  permanent replacement for GitHub Actions.
- When GitHub Actions returns to normal operation, new builds must return to GitHub
  Actions. Render should remain unused except for a later, separately justified
  contingency.
- The optional paid Render service is named `dsrm-render-builder` and uses a
  Docker-based Cron Job only as a base image for manually created One-Off Jobs. Its
  scheduled command is deliberately inert (`/bin/true`); it does not compile APKs.
- Paid Cron Jobs have a minimum service charge of US$1/month; One-Off Job compute is
  billed separately by usage. Render Free cannot use this service design.
- Render auto-deploy must remain disabled. Changes to builder infrastructure require
  a deliberate manual service deployment.

## 4. Duplicate and concurrency control

- Avoid starting a second build when an equivalent build is already running.
- Before dispatching a Render One-Off Job, check the service's One-Off Jobs page for
  an active equivalent build.
- Do not automatically queue a build for every small subsequent commit.
- A new build must use an explicitly selected source revision: the intended `main`
  snapshot or a full 40-character commit SHA.
- Failed builds may be retried manually after reviewing the failure; failures must
  not create automatic retry loops.

## 5. Artifact handling

- Build outputs must be exported to a persistent artifact destination before temporary
  workers are stopped.
- Render jobs upload the APK, SHA-256 checksum, and provenance JSON to a new private
  GitHub draft release. The draft is never published automatically and does not replace
  the primary GitHub Actions rolling release.
- Logs and build metadata must identify the build type and exact source commit.
- Verify the checksum and review the draft before publishing or distributing an APK.

## 6. Build infrastructure isolation

- All Render-only files live under `build-infra/render/`.
- This folder is infrastructure/configuration only. It is not an Android module, Gradle
  source set, CMake target, app asset directory, or APK input.
- The Render Docker build context is allowlisted to the builder scripts only. It does
  not bake the DSRM app source into the base image; the One-Off Job checks out the
  selected source revision at runtime.
- APK verification rejects any `build-infra/` path in the final APK.
- Never copy builder scripts, credentials, Render configuration, or dispatch tooling
  into Android assets, JNI libraries, resources, or distributable APKs.
- No Render API key or GitHub token may be committed to the repository or baked into
  the Docker image.

## 7. Implementation requirements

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


## 8. Deferred and pending work

- The Render contingency implementation was removed from the repository because it is incompatible with the owner's Render Free plan. No Render service was created and no Render build was run.

- GitHub Actions workflow triggers have not been changed as part of this work. The
  existing workflow is left untouched; its manual-only policy cleanup remains a
  separate deferred task for when the primary pipeline can be safely restored.
- The first Render build must be treated as an infrastructure validation, not as proof
  that the builder is production-ready. Check its logs and compare the resulting APK
  against the current workflow's package, signing, and ABI requirements.

---

This policy supersedes any previous expectation that every commit should produce an
APK.
