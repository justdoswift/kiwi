#!/usr/bin/env bash
# Build sweetest for Linux amd64 (Debian 12 / glibc 2.36, matches the FHT task images)
# inside a docker container. Uses (and creates on demand) a persistent builder container
# named sweetest-builder that holds clang-16 and the Blood 0.0.26 Linux toolchain.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
BUILDER="sweetest-builder"
BLOOD_VERSION="0.0.28"
BLOOD_TARBALL="/tmp/blood-linux-0.0.28-x86_64.tar.gz"
BLOOD_URL="https://github.com/anomalyco/blood/releases/download/v${BLOOD_VERSION}/blood-${BLOOD_VERSION}-linux-x86_64.tar.gz"
OUT="${REPO}/build/sweetest-linux-amd64"

if ! docker info >/dev/null 2>&1; then
  echo "docker is not running; start OrbStack/Docker first" >&2
  exit 1
fi

if [ ! -f "${BLOOD_TARBALL}" ]; then
  echo "downloading Blood ${BLOOD_VERSION} linux toolchain..."
  curl -sL -o "${BLOOD_TARBALL}" "${BLOOD_URL}"
fi

if docker ps -a --format '{{.Names}}' | grep -qx "${BUILDER}" && ! docker ps --format '{{.Names}}' | grep -qx "${BUILDER}"; then
  docker start "${BUILDER}" >/dev/null
fi

if ! docker ps -a --format '{{.Names}}' | grep -qx "${BUILDER}"; then
  echo "creating builder container ${BUILDER} (Debian 12 + clang-16 + Blood ${BLOOD_VERSION})..."
  docker run -d --name "${BUILDER}" --platform linux/amd64 \
    -v "${BLOOD_TARBALL}:/tmp/blood.tar.gz:ro" \
    -v "${REPO}:/work" \
    -v "${HOME}/.cache/blood:/root/.cache/blood" \
    debian:bookworm sleep infinity >/dev/null
  docker exec "${BUILDER}" bash -lc '
    set -e
    apt-get update -qq >/dev/null 2>&1
    apt-get install -y -qq clang-16 ca-certificates >/dev/null 2>&1
    mkdir -p /opt/blood
    tar -xzf /tmp/blood.tar.gz -C /opt/blood
    /opt/blood/blood --version
  '
fi

echo "building sweetest for linux-amd64..."
docker exec "${BUILDER}" bash -lc 'export PATH=/opt/blood:$PATH; export BLOOD_CC=clang-16; cd /work && blood build sweetest.main -o /work/build/sweetest-linux-amd64'
ls -la "${OUT}"
echo "done: ${OUT}"
