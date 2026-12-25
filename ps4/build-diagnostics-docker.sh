#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
image="mkwii-ps4-toolchain:openorbis-v0.5.4-ps4-kit-4bdb08c"
packager_image="mkwii-ps4-packager:openorbis-v0.5.4"
build_dir="${root}/artifacts/ps4-diagnostics"

if ! command -v docker >/dev/null 2>&1; then
    echo "Docker CLI not found; install or enable Docker before building." >&2
    exit 1
fi
if ! docker image inspect "${image}" >/dev/null 2>&1 ||
   ! docker image inspect "${packager_image}" >/dev/null 2>&1; then
    echo "Pinned build images are missing; run ./ps4/build-smoke-docker.sh first." >&2
    exit 1
fi

mkdir -p "${build_dir}"
docker run --rm \
    --network=none \
    --user "$(id -u):$(id -g)" \
    --env HOME=/tmp \
    --volume "${root}/ps4:/workspace/ps4:ro" \
    --volume "${build_dir}:/workspace/artifacts/ps4-diagnostics:rw" \
    --workdir /workspace \
    "${image}" \
    /bin/bash -lc '
        set -euo pipefail
        source "${PS4_KIT}/toolchain/env.sh"
        ps4_cmake -S /workspace/ps4 -B /workspace/artifacts/ps4-diagnostics -G Ninja \
            -DPS4_KIT_DIR="${PS4_KIT}" \
            -DPS4_KIT_NETFS=OFF
        cmake --build /workspace/artifacts/ps4-diagnostics --target mkwii_ps4_diagnostics_eboot
        cp /opt/ps4-kit/LICENSE /workspace/artifacts/ps4-diagnostics/ps4-kit-LICENSE.txt
    '

docker run --rm \
    --network=none \
    --user "$(id -u):$(id -g)" \
    --volume "${root}/ps4/package-diagnostics.sh:/workspace/package-diagnostics.sh:ro" \
    --volume "${build_dir}:/workspace/artifacts/ps4-diagnostics:rw" \
    --workdir /workspace \
    "${packager_image}" \
    /bin/bash /workspace/package-diagnostics.sh

echo "PS4 diagnostics eboot built inside Docker: ${build_dir}/mkwii_ps4_diagnostics_eboot/eboot.bin"
echo "PS4 diagnostics package built inside Docker: ${build_dir}/package/IV0000-MWPS40002_00-PS4DIAGNOSTICS00.pkg"
