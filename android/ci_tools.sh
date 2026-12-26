#!/bin/bash
# What android/build.sh needs, on GitHub's Ubuntu runner (.github/workflows/android.yml): packages, the NDK, .NET 10, Android's build tools; their places go into the job's environment
set -euo pipefail
sudo apt-get update -q; sudo apt-get install -y -q --no-install-recommends zsh ninja-build ccache bison flex glslang-tools patch patchelf unzip zip python3-fonttools python3-venv >/dev/null
mkdir -p tc && cd tc
curl -sSfLO --retry 4 https://dl.google.com/android/repository/android-ndk-r28c-linux.zip && unzip -q android-ndk-r28c-linux.zip && rm android-ndk-r28c-linux.zip
curl -sSfLo dotnet-install.sh --retry 4 https://dot.net/v1/dotnet-install.sh && bash dotnet-install.sh --channel 10.0 --install-dir "$PWD/dotnet" --no-path >/dev/null
{ yes || true; } | "$ANDROID_HOME/cmdline-tools/latest/bin/sdkmanager" 'platforms;android-35' 'build-tools;35.0.1' >/dev/null
{ echo "ANDROID_NDK_HOME=$PWD/android-ndk-r28c"; echo "DOTNET_ROOT=$PWD/dotnet"; echo "BUILD_TOOLS=$ANDROID_HOME/build-tools/35.0.1"; echo "ANDROID_JAR=$ANDROID_HOME/platforms/android-35/android.jar"
  echo "W=$GITHUB_WORKSPACE/work-android"; echo "CCACHE_DIR=$GITHUB_WORKSPACE/ccache"; echo "CCACHE_MAXSIZE=1500M"; } >> "$GITHUB_ENV"
sudo rm -rf /opt/hostedtoolcache/CodeQL /usr/share/swift /usr/local/.ghcup; df -h . | tail -1
