# DSRM Build

## Build process

- The official Android build runs on GitHub Actions.
- Builds are started manually from the Actions tab using the Build DSRM APK workflow.
- The workflow always checks out the latest main branch.
- The workflow only compiles the Release APK and uploads it as the DSRM-APK artifact.

## Intentionally excluded

The APK workflow does not run automated test suites, profiling, policy checks, APK audit scripts, historical builds, automatic retries, cleanup jobs, or release-management automation.

Build failures are shown directly in the GitHub Actions run. Start another run manually when a new build is needed.

## Build dependencies

The workflow installs the Android NDK, CMake, Android platform/build tools, and Gradle, then downloads the GPU driver archives required by the Android package.

No CI credentials or provider secrets are embedded in the APK.
