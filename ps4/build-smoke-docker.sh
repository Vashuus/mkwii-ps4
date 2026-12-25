#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
image="mkwii-ps4-toolchain:openorbis-v0.5.4-ps4-kit-4bdb08c"
packager_image="mkwii-ps4-packager:openorbis-v0.5.4"
build_dir="${root}/artifacts/ps4-smoke"

if ! command -v docker >/dev/null 2>&1; then
    echo "Docker CLI not found; install or enable Docker before building." >&2
    exit 1
fi

mkdir -p "${build_dir}"
docker build \
    --file "${root}/ps4/docker/Dockerfile" \
    --tag "${image}" \
    "${root}/ps4/docker"

docker build \
    --file "${root}/ps4/docker/Dockerfile.packager" \
    --tag "${packager_image}" \
    "${root}/ps4/docker"

docker run --rm \
    --network=none \
    --user "$(id -u):$(id -g)" \
    --env HOME=/tmp \
    --volume "${root}/ps4:/workspace/ps4:ro" \
    --volume "${build_dir}:/workspace/artifacts/ps4-smoke:rw" \
    --workdir /workspace \
    "${image}" \
    /bin/bash -lc '
        set -euo pipefail
        source "${PS4_KIT}/toolchain/env.sh"
        ps4_cmake -S /workspace/ps4 -B /workspace/artifacts/ps4-smoke -G Ninja \
            -DPS4_KIT_DIR="${PS4_KIT}" \
            -DPS4_KIT_NETFS=OFF
        cmake --build /workspace/artifacts/ps4-smoke --target mkwii_ps4_smoke_eboot
    '

docker run --rm \
    --network=none \
    --user "$(id -u):$(id -g)" \
    --volume "${root}/ps4/package-smoke.sh:/workspace/package-smoke.sh:ro" \
    --volume "${build_dir}:/workspace/artifacts/ps4-smoke:rw" \
    --workdir /workspace \
    "${packager_image}" \
    /bin/bash /workspace/package-smoke.sh

echo "PS4 smoke eboot built inside Docker: ${build_dir}/mkwii_ps4_smoke_eboot/eboot.bin"
echo "PS4 smoke package built inside Docker: ${build_dir}/package/IV0000-MWPS40001_00-SMOKETEST0000000.pkg"
