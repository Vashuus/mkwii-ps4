FROM ubuntu:24.04

ARG DEBIAN_FRONTEND=noninteractive
ARG LLVM_MAJOR=21
ARG LLVM_SOURCE_VERSION=21.1.6
ARG OPENORBIS_VERSION=v0.5.4
ARG OPENORBIS_SHA256=3c7cd5bb593ca74fa1c13fd59f3938dc0fc07985167f7275063019e63abe4526
ARG PACBREW_OPENORBIS_REV=16f27e38760ea21eaf1187d0edbf4342c4a44021
ARG PACBREW_PS4_CMAKE_SHA256=2b74e57e47fcb4aaead0006d0c1a91f1222002cd572b0e6b0e4ca6d9e0e86dc4
ARG PACBREW_MUSL_REV=140a653299ffcb1457bc63a5ab1f507d7bb37c54
ARG PACBREW_MUSL_SHA256=9f2ad49bd688411cab088a55361664dcc8ae9eab5fa0112029263f7dbe583b63
ARG ORBIS_LIB_GEN_VERSION=1.3
ARG ORBIS_LIB_GEN_SHA256=050b4898510dc6836c0d14a54d740c81be9ce376b1f2f8a5e57699eb82d584cf
ARG PACBREW_LIBC_INTERNAL_SHA256=b13d45fb931c6eb3515bf5c3eafd8d0ca028b9af0dd32807760d6ce1c0cce617
ARG PS4_KIT_REV=4bdb08c205790640eb164226f5d6d754245599e3
ARG BUILD_JOBS=4

ENV OPENORBIS=/opt/pacbrew/ps4/openorbis \
    PS4_KIT=/opt/ps4-kit \
    PS4_KIT_DIR=/opt/ps4-kit \
    PSB=/opt/ps4kit-build \
    PS4_SYSROOT=/opt/ps4kit-build/sysroot \
    CLANG_VER=${LLVM_MAJOR} \
    LLVM_VER=${LLVM_SOURCE_VERSION} \
    JOBS=${BUILD_JOBS}

RUN set -eux; \
    apt-get update; \
    apt-get install -y --no-install-recommends \
        bash bison build-essential ca-certificates cmake curl flex git gnupg \
        libedit-dev libffi-dev libxml2-dev libzstd-dev lld make ninja-build \
        pkg-config python3 tar xz-utils zlib1g-dev; \
    curl -fsSL https://apt.llvm.org/llvm-snapshot.gpg.key \
        -o /usr/share/keyrings/llvm-archive-keyring.asc; \
    gpg --dearmor \
        -o /usr/share/keyrings/llvm-archive-keyring.gpg \
        /usr/share/keyrings/llvm-archive-keyring.asc; \
    printf 'deb [signed-by=/usr/share/keyrings/llvm-archive-keyring.gpg] https://apt.llvm.org/noble/ llvm-toolchain-noble-%s main\n' "${LLVM_MAJOR}" \
        > /etc/apt/sources.list.d/llvm.list; \
    apt-get update; \
    apt-get install -y --no-install-recommends \
        "clang-${LLVM_MAJOR}" "lld-${LLVM_MAJOR}" "llvm-${LLVM_MAJOR}" "llvm-${LLVM_MAJOR}-dev"; \
    rm -rf /var/lib/apt/lists/*

RUN set -eux; \
    mkdir -p /tmp/openorbis /opt/pacbrew/ps4/openorbis; \
    curl -fsSL \
        "https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/download/${OPENORBIS_VERSION}/toolchain-llvm-18.tar.gz" \
        -o /tmp/openorbis.tar.gz; \
    echo "${OPENORBIS_SHA256}  /tmp/openorbis.tar.gz" | sha256sum --check -; \
    tar -xzf /tmp/openorbis.tar.gz -C /tmp/openorbis; \
    toolchain_root=/tmp/openorbis/OpenOrbis/PS4Toolchain; \
    test -d "${toolchain_root}"; \
    cp -a "${toolchain_root}/." /opt/pacbrew/ps4/openorbis/; \
    mkdir -p /opt/pacbrew/ps4/openorbis/cmake /opt/pacbrew/ps4/openorbis/bin; \
    curl -fsSL \
        "https://github.com/OpenOrbis/orbis-lib-gen/releases/download/v${ORBIS_LIB_GEN_VERSION}/lib.tar.gz" \
        -o /tmp/orbis-libs.tar.gz; \
    echo "${ORBIS_LIB_GEN_SHA256}  /tmp/orbis-libs.tar.gz" | sha256sum --check -; \
    mkdir -p /tmp/orbis-libs; \
    tar -xzf /tmp/orbis-libs.tar.gz -C /tmp/orbis-libs; \
    cp -a /tmp/orbis-libs/lib/. /opt/pacbrew/ps4/openorbis/lib/; \
    curl -fsSL \
        "https://raw.githubusercontent.com/PacBrew/ps4-openorbis/${PACBREW_OPENORBIS_REV}/orbis-lib-gen/libSceLibcInternal.so" \
        -o /tmp/libSceLibcInternal.so; \
    echo "${PACBREW_LIBC_INTERNAL_SHA256}  /tmp/libSceLibcInternal.so" | sha256sum --check -; \
    install -m 0644 /tmp/libSceLibcInternal.so /opt/pacbrew/ps4/openorbis/lib/libSceLibcInternal.so; \
    curl -fsSL \
        "https://raw.githubusercontent.com/PacBrew/ps4-openorbis/${PACBREW_OPENORBIS_REV}/vars/ps4.cmake" \
        -o /tmp/ps4.cmake; \
    echo "${PACBREW_PS4_CMAKE_SHA256}  /tmp/ps4.cmake" | sha256sum --check -; \
    install -m 0644 /tmp/ps4.cmake /opt/pacbrew/ps4/openorbis/cmake/ps4.cmake; \
    ln -s "$(command -v clang-${LLVM_MAJOR})" /opt/pacbrew/ps4/openorbis/bin/clang; \
    ln -s "$(command -v clang++-${LLVM_MAJOR})" /opt/pacbrew/ps4/openorbis/bin/clang++; \
    ln -s "$(command -v ld.lld-${LLVM_MAJOR})" /opt/pacbrew/ps4/openorbis/bin/ld.lld; \
    ln -s "$(command -v llvm-ar-${LLVM_MAJOR})" /opt/pacbrew/ps4/openorbis/bin/llvm-ar; \
    ln -s "$(command -v llvm-ranlib-${LLVM_MAJOR})" /opt/pacbrew/ps4/openorbis/bin/llvm-ranlib; \
    ln -s "$(command -v llvm-strip-${LLVM_MAJOR})" /opt/pacbrew/ps4/openorbis/bin/llvm-strip; \
    ln -s linux/create-fself /opt/pacbrew/ps4/openorbis/bin/create-fself; \
    curl -fsSL \
        "https://github.com/PacBrew/ps4-openorbis-musl/archive/${PACBREW_MUSL_REV}.tar.gz" \
        -o /tmp/ps4-musl.tar.gz; \
    echo "${PACBREW_MUSL_SHA256}  /tmp/ps4-musl.tar.gz" | sha256sum --check -; \
    mkdir -p /tmp/ps4-musl; \
    tar -xzf /tmp/ps4-musl.tar.gz --strip-components=1 -C /tmp/ps4-musl; \
    cd /tmp/ps4-musl; \
    sh ./configure --target=x86_64-scei-ps4 --prefix=/opt/pacbrew/ps4/openorbis \
        --disable-shared CC=/opt/pacbrew/ps4/openorbis/bin/clang \
        CFLAGS="-fPIC -DPS4 -D_LIBUNWIND_IS_BAREMETAL=1 -DPS4_FLEXIBLE_MEMORY=1"; \
    make --quiet -j"${BUILD_JOBS}"; \
    chmod +x tools/install.sh; \
    make --quiet DESTDIR=/tmp/ps4-musl-stage install; \
    cp -a /tmp/ps4-musl-stage/opt/pacbrew/ps4/openorbis/. /opt/pacbrew/ps4/openorbis/; \
    test -x /opt/pacbrew/ps4/openorbis/bin/create-fself; \
    test -f /opt/pacbrew/ps4/openorbis/lib/crt1.o; \
    test -f /opt/pacbrew/ps4/openorbis/lib/libunwind.a; \
    rm -rf /tmp/openorbis /tmp/openorbis.tar.gz /tmp/orbis-libs /tmp/orbis-libs.tar.gz \
        /tmp/libSceLibcInternal.so /tmp/ps4.cmake /tmp/ps4-musl /tmp/ps4-musl-stage \
        /tmp/ps4-musl.tar.gz

RUN set -eux; \
    git init "${PS4_KIT}"; \
    git -C "${PS4_KIT}" remote add origin https://github.com/iHaiDeeZ/ps4-kit.git; \
    git -C "${PS4_KIT}" fetch --depth 1 origin "${PS4_KIT_REV}"; \
    git -C "${PS4_KIT}" checkout --detach FETCH_HEAD; \
    test "$(git -C "${PS4_KIT}" rev-parse HEAD)" = "${PS4_KIT_REV}"

RUN chmod +x "${PS4_KIT}/toolchain/prepare-sysroot.sh" \
    && bash "${PS4_KIT}/toolchain/prepare-sysroot.sh" \
    && bash "${PS4_KIT}/toolchain/build-libcxx.sh" \
    && test -f "${PS4_SYSROOT}/lib/libc++.a" \
    && test -f "${PS4_SYSROOT}/lib/libc++abi.a"

WORKDIR /workspace
