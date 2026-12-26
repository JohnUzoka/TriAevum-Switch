#!/usr/bin/env bash
set -euo pipefail

script_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
repo_root=$(cd -- "${script_dir}/../.." && pwd)
work_dir=${MM3D_WORK_DIR:-"${HOME}/Downloads/MM3D-PC-Linux/work"}
generated_dir=${MM3D_GENERATED_DIR:-"${HOME}/mm3d-switch/cpp"}
build_dir=${MM3D_SWITCH_BUILD_DIR:-"${repo_root}/build-switch"}
nlohmann_dir=${MM3D_NLOHMANN_JSON_DIR:-"${HOME}/mm3d-switch/njson/share/cmake/nlohmann_json"}

program=${work_dir}/aot_program.json
selection=${work_dir}/mm3d_functions.json
code_bin=${work_dir}/code_thumbfree.bin
generator=${repo_root}/tools/oot3d/native_a32_runtime/generate_whole_aot_cpp.py

for input in "${program}" "${selection}" "${code_bin}" "${generator}" \
             "${nlohmann_dir}/nlohmann_jsonConfig.cmake"; do
    if [[ ! -f ${input} ]]; then
        printf 'required MM3D build input does not exist: %s\n' "${input}" >&2
        exit 2
    fi
done

if [[ -z ${DEVKITPRO:-} ]]; then
    if [[ -f /opt/devkitpro/cmake/Switch.cmake ]]; then
        export DEVKITPRO=/opt/devkitpro
    elif [[ -f ${HOME}/.local/oot3dre-devkitpro-root/opt/devkitpro/cmake/Switch.cmake ]]; then
        export DEVKITPRO=${HOME}/.local/oot3dre-devkitpro-root/opt/devkitpro
    else
        printf 'DEVKITPRO is unset and Switch.cmake was not found.\n' >&2
        exit 2
    fi
fi

toolchain=${DEVKITPRO}/cmake/Switch.cmake
if [[ ! -f ${toolchain} ]]; then
    printf 'Switch CMake toolchain does not exist: %s\n' "${toolchain}" >&2
    exit 2
fi

log_root=${build_dir}/mm3d-build-logs
mkdir -p -- "${log_root}"
log_dir=$(mktemp -d "${log_root}/$(date +%Y%m%d-%H%M%S)-XXXXXX")

run_logged() {
    local stage=$1
    shift
    printf '\n[%s] logging to %s/%s.log\n' "${stage}" "${log_dir}" "${stage}"
    "$@" 2>&1 | tee "${log_dir}/${stage}.log"
}

printf 'MM3D work:      %s\nGenerated C++:  %s\nBuild directory: %s\nLogs:           %s\n' \
    "${work_dir}" "${generated_dir}" "${build_dir}" "${log_dir}"

run_logged generate python3 "${generator}" \
    --program "${program}" \
    --selection "${selection}" \
    --code "${code_bin}" \
    --output "${generated_dir}" \
    --shards 256 \
    --shard-strategy affinity

run_logged configure cmake \
    -S "${repo_root}" \
    -B "${build_dir}" \
    -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="${toolchain}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DOOT3D_MM3D_BUILD=ON \
    -DOOT3D_ENABLE_VULKAN_RENDERER=OFF \
    -DOOT3D_WHOLE_AOT_PRODUCT_MODE=OFF \
    -DOOT3D_REQUIRE_WHOLE_AOT=ON \
    -DOOT3D_REBUILD_WHOLE_AOT=ON \
    -DOOT3D_REGENERATE_WHOLE_AOT=OFF \
    -DOOT3D_WHOLE_AOT_GENERATED_DIR="${generated_dir}" \
    -DOOT3D_WHOLE_AOT_PROGRAM="${program}" \
    -DOOT3D_WHOLE_AOT_SELECTION="${selection}" \
    -DOOT3D_WHOLE_AOT_CODE_BIN="${code_bin}" \
    -Dnlohmann_json_DIR="${nlohmann_dir}"

run_logged build cmake --build "${build_dir}" \
    --target oot3d_native_game_nro \
    -j 12

shader=${repo_root}/runtime/three_ds_recomp/src/fast/shaders/opengl/default.shader.glsl
environment_dir=${repo_root}/runtime/triaevum_resources/environments
if [[ ! -s ${shader} || ! -d ${environment_dir} ]]; then
    printf 'required runtime resource inputs are missing: %s or %s\n' \
        "${shader}" "${environment_dir}" >&2
    exit 2
fi
resource_work=${build_dir}/mm3d-resource-staging
mkdir -p -- "${resource_work}/shaders/opengl" "${resource_work}/environments"
cp -- "${shader}" "${resource_work}/shaders/opengl/default.shader.glsl"
environment_files=("${environment_dir}"/*.environment.json)
if [[ ! -e ${environment_files[0]} ]]; then
    printf 'no runtime environment profiles were found in %s\n' "${environment_dir}" >&2
    exit 2
fi
cp -- "${environment_files[@]}" "${resource_work}/environments/"
run_logged resources cmake -E chdir "${resource_work}" \
    cmake -E tar cf "${build_dir}/resources.o2r" --format=zip shaders environments

nro=${build_dir}/mm3d_switch.nro
if [[ ! -s ${nro} ]]; then
    printf 'Build returned success but the NRO is missing or empty: %s\n' "${nro}" >&2
    exit 1
fi
printf '\nNRO: '
stat -c '%n (%s bytes)' "${nro}"
if [[ ! -s ${build_dir}/resources.o2r ]]; then
    printf 'Resource archive is missing or empty: %s\n' \
        "${build_dir}/resources.o2r" >&2
    exit 1
fi
stat -c '%n (%s bytes)' "${build_dir}/resources.o2r"
run_logged shaders python3 "${script_dir}/build-mm3d-shaders.py"
printf 'Logs: %s\n' "${log_dir}"
