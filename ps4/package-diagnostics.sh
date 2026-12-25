#!/usr/bin/env bash
set -euo pipefail

toolchain="${OO_PS4_TOOLCHAIN:?OO_PS4_TOOLCHAIN must point to the OpenOrbis tools}"
artifact_dir=/workspace/artifacts/ps4-diagnostics
eboot="${artifact_dir}/mkwii_ps4_diagnostics_eboot/eboot.bin"
license="${artifact_dir}/ps4-kit-LICENSE.txt"
package_dir="${artifact_dir}/package"
package_name=IV0000-MWPS40002_00-PS4DIAGNOSTICS00.pkg
content_id="${package_name%.pkg}"
title_id=MWPS40002
work_dir="$(mktemp -d)"
pkgtool="${toolchain}/bin/linux/PkgTool.Core"
trap 'rm -rf -- "$work_dir"' EXIT

if [[ ! -s "${eboot}" ]]; then
    echo "Diagnostics eboot not found; build it before packaging: ${eboot}" >&2
    exit 1
fi
if [[ ! -s "${license}" ]]; then
    echo "ps4-kit license notice not found: ${license}" >&2
    exit 1
fi

mkdir -p "${work_dir}/root/sce_sys/about" "${work_dir}/out" "${package_dir}"
cp "${eboot}" "${work_dir}/root/eboot.bin"
cp "${license}" "${work_dir}/root/sce_sys/about/ps4-kit-LICENSE.txt"
cd "${work_dir}/root"

"${pkgtool}" sfo_new sce_sys/param.sfo
"${pkgtool}" sfo_setentry sce_sys/param.sfo APP_TYPE --type Integer --maxsize 4 --value 1
"${pkgtool}" sfo_setentry sce_sys/param.sfo APP_VER --type Utf8 --maxsize 8 --value 01.04
"${pkgtool}" sfo_setentry sce_sys/param.sfo ATTRIBUTE --type Integer --maxsize 4 --value 0
"${pkgtool}" sfo_setentry sce_sys/param.sfo CATEGORY --type Utf8 --maxsize 4 --value gd
"${pkgtool}" sfo_setentry sce_sys/param.sfo CONTENT_ID --type Utf8 --maxsize 48 --value "${content_id}"
"${pkgtool}" sfo_setentry sce_sys/param.sfo DOWNLOAD_DATA_SIZE --type Integer --maxsize 4 --value 0
"${pkgtool}" sfo_setentry sce_sys/param.sfo SYSTEM_VER --type Integer --maxsize 4 --value 0
"${pkgtool}" sfo_setentry sce_sys/param.sfo TITLE --type Utf8 --maxsize 128 --value "MK Wii PS4 Diagnostics"
"${pkgtool}" sfo_setentry sce_sys/param.sfo TITLE_ID --type Utf8 --maxsize 12 --value "${title_id}"
"${pkgtool}" sfo_setentry sce_sys/param.sfo VERSION --type Utf8 --maxsize 8 --value 01.04

"${toolchain}/bin/linux/create-gp4" \
    -out "${work_dir}/root/diagnostics.gp4" \
    --content-id="${content_id}" \
    --files "eboot.bin sce_sys/param.sfo sce_sys/about/ps4-kit-LICENSE.txt"
"${pkgtool}" pkg_build "${work_dir}/root/diagnostics.gp4" "${work_dir}/out"

pkg="${work_dir}/out/${package_name}"
if [[ ! -s "${pkg}" ]]; then
    echo "PkgTool did not produce the expected package: ${pkg}" >&2
    exit 1
fi

"${pkgtool}" pkg_validate "${pkg}"
"${pkgtool}" pkg_extract --verbose "${pkg}" "${work_dir}/extracted"
test -s "${work_dir}/extracted/uroot/eboot.bin"
cmp "${eboot}" "${work_dir}/extracted/uroot/eboot.bin"
cmp "${license}" "${work_dir}/extracted/uroot/sce_sys/about/ps4-kit-LICENSE.txt"
sfo_entry="$("${pkgtool}" pkg_listentries "${pkg}" | awk '$NF == "PARAM_SFO" { print $4 }')"
if [[ ! "${sfo_entry}" =~ ^[0-9]+$ ]]; then
    echo "Could not locate PARAM_SFO in the generated package." >&2
    exit 1
fi
"${pkgtool}" pkg_extractentry "${pkg}" "${sfo_entry}" "${work_dir}/param.sfo"
test -s "${work_dir}/param.sfo"
"${pkgtool}" sfo_listentries "${work_dir}/param.sfo" \
    | grep -F "TITLE_ID" \
    | grep -F "${title_id}" >/dev/null

temporary_package="${package_dir}/.${package_name}.tmp.$$"
cp "${pkg}" "${temporary_package}"
mv -f "${temporary_package}" "${package_dir}/${package_name}"

echo "Validated fake/homebrew PKG: ${package_dir}/${package_name}"
sha256sum "${package_dir}/${package_name}"
