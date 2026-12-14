#!/bin/sh
# Builds the BioShock Remastered Android APK in Docker (Dual-Mode):
#   Clean-Room Lazy JIT APK (zero copyrighted game files needed at build time):
#     ./build.sh --lazy
#   Self-Build AOT APK (precompiled ARM64 AOT + Lazy-JIT fallback from your own PC copy):
#     ./build.sh "/path/to/BioShock Remastered"
#     ./build.sh "/path/to/BioShockRemastered.zip"
# Result: out/BioShockRemastered-Android-<version>-lazy.apk or out/BioShockRemastered-Android-<version>-aot.apk
set -e
cd "$(dirname "$0")"
ARG1=${1:---lazy}
IMAGE=${IMAGE:-bsr-build}
if ! docker image inspect "$IMAGE" >/dev/null 2>&1; then
  if docker image inspect fc2-build:1 >/dev/null 2>&1; then
    IMAGE=fc2-build:1
  else
    docker build --platform linux/amd64 -t "$IMAGE" build
  fi
fi
mkdir -p work/home
if [ "$ARG1" = "--lazy" ]; then
  docker run --rm --platform linux/amd64 -u "$(id -u):$(id -g)" -e HOME=/w/work/home \
    ${JOBS:+-e JOBS=$JOBS} \
    -v "$PWD:/w" "$IMAGE" sh /w/tools/build_lazy_all.sh
  exit 0
fi
GAME=$ARG1
[ -e "$GAME" ] || { echo "$GAME does not exist"; exit 2; }
if [ -d "$GAME" ]; then
  GAME_MOUNT=$(cd "$GAME" && pwd)
  GAME_ARG=/game
else
  GAME_MOUNT=$(cd "$(dirname "$GAME")" && pwd)
  GAME_ARG="/game/$(basename "$GAME")"
fi
docker run --rm --platform linux/amd64 -u "$(id -u):$(id -g)" -e HOME=/w/work/home \
  ${JOBS:+-e JOBS=$JOBS} \
  -v "$PWD:/w" -v "$GAME_MOUNT:/game:ro" "$IMAGE" sh /w/tools/build_all.sh "$GAME_ARG"
