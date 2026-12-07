#!/usr/bin/env bash
#
# Builds all (or selected) FabGL2 apps with ESP-IDF.
#
# Usage (from an ESP-IDF shell, i.e. after ". $IDF_PATH/export.sh"):
#
#   tools/build_apps.sh                  # build all apps
#   tools/build_apps.sh Sprites          # build only apps whose path contains "Sprites"
#
# Build directories are created under ./build_apps/ (in the app folders only the ignored
# dependencies.lock written by the IDF Component Manager is created).

set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="${ROOT}/build_apps"
FILTER="${1:-}"

mkdir -p "${OUT}"
ok=0; fail=0; failed=()

while IFS= read -r dir; do
  rel="${dir#${ROOT}/apps/}"
  [[ -n "${FILTER}" && "${rel}" != *"${FILTER}"* ]] && continue
  name="${rel//\//_}"
  bdir="${OUT}/${name}"
  echo "=== Building ${rel}"
  if idf.py -C "${dir}" -B "${bdir}" -D SDKCONFIG="${bdir}/sdkconfig" build > "${bdir}.log" 2>&1; then
    ok=$((ok + 1))
  else
    fail=$((fail + 1)); failed+=("${rel}")
    echo "    FAILED (see ${bdir}.log)"
  fi
done < <(find "${ROOT}/apps" -name sdkconfig.defaults -not -path "*/build/*" -exec dirname {} \; | sort)

echo
echo "Succeeded: ${ok}   Failed: ${fail}"
for f in ${failed[@]+"${failed[@]}"}; do echo "  ${f}"; done
[[ ${fail} -eq 0 ]]
