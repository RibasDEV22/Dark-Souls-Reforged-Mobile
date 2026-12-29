FROM ubuntu:24.04
ARG DEBIAN_FRONTEND=noninteractive

ENV ANDROID_HOME=/opt/android-sdk \
    ANDROID_SDK_ROOT=/opt/android-sdk \
    ANDROID_NDK_HOME=/opt/android-sdk/ndk/26.1.10909125 \
    JAVA_HOME=/usr/lib/jvm/java-17-openjdk-amd64 \
    GRADLE_HOME=/opt/gradle/gradle-8.7 \
    DSRM_REPOSITORY=RibasDEV22/DSRM-Core \
    PATH=/opt/gradle/gradle-8.7/bin:/opt/android-sdk/cmdline-tools/latest/bin:/opt/android-sdk/platform-tools:/opt/android-sdk/build-tools/34.0.0:/opt/android-sdk/ndk/26.1.10909125/toolchains/llvm/prebuilt/linux-x86_64/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin

RUN apt-get update \
    && apt-get install -y --no-install-recommends \
       ca-certificates curl git gh unzip zip file jq python3 \
       openjdk-17-jdk-headless build-essential make \
       libc6 libstdc++6 zlib1g libncurses6 libtinfo6 \
    && rm -rf /var/lib/apt/lists/*

RUN set -eux; \
    mkdir -p "$ANDROID_HOME/cmdline-tools"; \
    curl --fail --location --retry 3 \
      "https://dl.google.com/android/repository/commandlinetools-linux-11076708_latest.zip" \
      --output /tmp/android-cmdline-tools.zip; \
    echo "2d2d50857e4eb553af5a6dc3ad507a17adf43d115264b1afc116f95c92e5e258  /tmp/android-cmdline-tools.zip" | sha256sum --check -; \
    unzip -q /tmp/android-cmdline-tools.zip -d "$ANDROID_HOME/cmdline-tools"; \
    mv "$ANDROID_HOME/cmdline-tools/cmdline-tools" "$ANDROID_HOME/cmdline-tools/latest"; \
    rm /tmp/android-cmdline-tools.zip

RUN set -eux; \
    yes | sdkmanager --sdk_root="$ANDROID_HOME" --licenses >/dev/null || true; \
    sdkmanager --sdk_root="$ANDROID_HOME" --install \
      "platforms;android-34" \
      "build-tools;34.0.0" \
      "ndk;26.1.10909125" \
      "cmake;3.22.1"; \
    test -x "$ANDROID_HOME/ndk/26.1.10909125/shader-tools/linux-x86_64/glslc"

RUN set -eux; \
    mkdir -p /opt/gradle; \
    curl --fail --location --retry 3 \
      "https://services.gradle.org/distributions/gradle-8.7-bin.zip" \
      --output /tmp/gradle.zip; \
    echo "544c35d6bd849ae8a5ed0bcea39ba677dc40f49df7d1835561582da2009b961d  /tmp/gradle.zip" | sha256sum --check -; \
    unzip -q /tmp/gradle.zip -d /opt/gradle; \
    rm /tmp/gradle.zip; \
    java -version; \
    gradle --version

RUN mkdir -p /opt/dsrm-builder /workspace
COPY build-infra/render/build.sh /opt/dsrm-builder/build.sh
COPY build-infra/render/verify_apk.py /opt/dsrm-builder/verify_apk.py
RUN chmod 0755 /opt/dsrm-builder/build.sh /opt/dsrm-builder/verify_apk.py

WORKDIR /workspace
CMD ["/bin/true"]
