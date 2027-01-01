#!/usr/bin/env bash
#
# Generates the FabGL2 HTML documentation (API reference, User Guide and app pages) ready to be uploaded
# to https://www.fabglib.org.
#
# It regenerates docs/html from scratch with Doxygen (docs/Doxyfile) and checks the result: the build fails if
# Doxygen reports warnings (docs/doxygen_warnings.log) or if the main pages are missing.
# The content of docs/html is the site: upload it as it is (index.html at the site root).
#
# On macOS it also builds the FabGL Emulator app (Extras/FabGLEmulator, universal) and puts it on the site as
# docs/html/FabGL_Emulator_macOS.zip (the "Try it on your Mac" links), like the tutorial PDF.
#
# Requirements: doxygen, graphviz (dot) and python3 (used by docs/readme_filter.py for the app READMEs);
# for the emulator, the Xcode command line tools and CMake.
# On macOS: brew install doxygen graphviz cmake
#
# Usage:
#
#   tools/build_docs.sh          # generate docs/html
#   tools/build_docs.sh -z       # also create build_docs/fabgl-docs-<version>.zip (content of docs/html)
#   tools/build_docs.sh -w       # do not fail on Doxygen warnings (they are still printed)
#   tools/build_docs.sh -s       # after generating, serve docs/html on http://localhost:8000 to check it
#   tools/build_docs.sh -n       # do not build the emulator app (the site then has no FabGL_Emulator_macOS.zip)
#
# Options can be combined, e.g. "tools/build_docs.sh -z -s".

set -u

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DOCS="${ROOT}/docs"
HTML="${DOCS}/html"
WARNLOG="${DOCS}/doxygen_warnings.log"

ZIP=0
ALLOWWARNINGS=0
SERVE=0
EMULATOR=1
EMUZIP="FabGL_Emulator_macOS.zip"

for arg in "$@"; do
  case "${arg}" in
    -z) ZIP=1 ;;
    -w) ALLOWWARNINGS=1 ;;
    -s) SERVE=1 ;;
    -n) EMULATOR=0 ;;
    -h|--help)
      sed -n '2,26p' "$0" | sed 's/^# \{0,1\}//'
      exit 0 ;;
    *)
      echo "Unknown option: ${arg} (use -h for help)" >&2
      exit 1 ;;
  esac
done

fail() {
  echo "ERROR: $*" >&2
  exit 1
}

# check the required tools
for tool in doxygen dot python3; do
  command -v "${tool}" >/dev/null 2>&1 || fail "'${tool}' not found. Install doxygen, graphviz and python3."
done
[ -x "${DOCS}/readme_filter.py" ] || fail "docs/readme_filter.py is missing or not executable"

VERSION="$(sed -n 's/^PROJECT_NUMBER *= *//p' "${DOCS}/Doxyfile" | tr -d '"[:space:]')"
MANIFEST_VERSION="$(sed -n 's/^version: *//p' "${ROOT}/components/fabgl/idf_component.yml" | tr -d '"[:space:]')"
[ "${VERSION}" = "${MANIFEST_VERSION}" ] || fail "PROJECT_NUMBER in docs/Doxyfile (${VERSION}) differs from the version in components/fabgl/idf_component.yml (${MANIFEST_VERSION})"
# the FabBASIC manual must be rebuilt after every change of FabBASIC (tools/build_basic_docs.py)
BASIC_HASH="$(python3 "${ROOT}/tools/build_basic_docs.py" --hash)" || fail "tools/build_basic_docs.py --hash failed"
[ "${BASIC_HASH}" = "$(cat "${DOCS}/fabbasic/sources.sha256" 2>/dev/null)" ] || \
  fail "the FabBASIC manuals (docs/fabbasic/FabBASIC_Manual.pdf, FabBASIC_Manuale.pdf) are older than the FabBASIC sources: run tools/build_basic_docs.py"
# the same for the CPU Simulator (tools/build_cpusim_docs.py)
CPUSIM_HASH="$(python3 "${ROOT}/tools/build_cpusim_docs.py" --hash)" || fail "tools/build_cpusim_docs.py --hash failed"
[ "${CPUSIM_HASH}" = "$(cat "${DOCS}/cpusimulator/sources.sha256" 2>/dev/null)" ] || \
  fail "the CPU Simulator manuals (docs/cpusimulator/CPUSimulator_Manual.pdf, CPUSimulator_Manuale.pdf) are older than their sources: run tools/build_cpusim_docs.py"
# the same for SongPlayer (tools/build_songplayer_docs.py)
SONGPLAYER_HASH="$(python3 "${ROOT}/tools/build_songplayer_docs.py" --hash)" || fail "tools/build_songplayer_docs.py --hash failed"
[ "${SONGPLAYER_HASH}" = "$(cat "${DOCS}/songplayer/sources.sha256" 2>/dev/null)" ] || \
  fail "the SongPlayer tutorials (docs/songplayer/SongPlayer_Tutorial.pdf, SongPlayer_Tutorial_it.pdf) are older than their sources: run tools/build_songplayer_docs.py"
# the same for the FabTouch reference (tools/build_touch_docs.py)
FABTOUCH_HASH="$(python3 "${ROOT}/tools/build_touch_docs.py" --hash)" || fail "tools/build_touch_docs.py --hash failed"
[ "${FABTOUCH_HASH}" = "$(cat "${DOCS}/fabtouch/sources.sha256" 2>/dev/null)" ] || \
  fail "the FabTouch reference (docs/fabtouch/FabTouch_Reference.pdf) is older than its sources: run tools/build_touch_docs.py"

echo "FabGL2 documentation ${VERSION}"
echo "  doxygen $(doxygen --version), $(dot -V 2>&1 | head -1)"

# generate (from scratch, so no stale pages remain)
rm -rf "${HTML}"
LOG="$(mktemp -t fabgl_doxygen.XXXXXX)"
echo "Running Doxygen..."
( cd "${DOCS}" && doxygen Doxyfile ) >"${LOG}" 2>&1
RC=$?
if [ ${RC} -ne 0 ]; then
  tail -30 "${LOG}" >&2
  fail "Doxygen failed (exit code ${RC}), full output in ${LOG}"
fi
rm -f "${LOG}"

# warnings
if [ -s "${WARNLOG}" ]; then
  echo
  echo "Doxygen warnings ($(wc -l < "${WARNLOG}" | tr -d ' ') lines, see docs/doxygen_warnings.log):"
  head -40 "${WARNLOG}"
  echo
  [ ${ALLOWWARNINGS} -eq 1 ] || fail "fix the warnings above, or run with -w to ignore them"
fi

# sanity checks
for page in index.html guide.html guide_apps.html annotated.html; do
  [ -f "${HTML}/${page}" ] || fail "docs/html/${page} was not generated"
done
EXPAGES=$(ls "${HTML}"/app__*.html 2>/dev/null | wc -l | tr -d ' ')
READMES=$(find "${ROOT}/apps" -name sdkconfig.defaults -not -path "*/build/*" -execdir test -f README.md \; -print | wc -l | tr -d ' ')
[ "${EXPAGES}" -eq "${READMES}" ] || fail "${READMES} app READMEs but ${EXPAGES} app pages: add the missing READMEs to INPUT in docs/Doxyfile"

# the emulator app (macOS only)
if [ ${EMULATOR} -eq 1 ]; then
  [ "$(uname)" = "Darwin" ] || fail "the emulator app is built on macOS only: run with -n to skip it"
  command -v cmake >/dev/null 2>&1 || fail "'cmake' not found (needed for the emulator app, or run with -n)"
  echo "Building the FabGL Emulator app..."
  ELOG="$(mktemp -t fabgl_emulator.XXXXXX)"
  "${ROOT}/Extras/FabGLEmulator/build.sh" -p "${HTML}/${EMUZIP}" >"${ELOG}" 2>&1 || {
    tail -30 "${ELOG}" >&2
    fail "emulator build failed, full output in ${ELOG}"
  }
  rm -f "${ELOG}"
  echo "  ${EMUZIP}: $(du -h "${HTML}/${EMUZIP}" | cut -f1)"
else
  echo "WARNING: emulator app not built, the \"Try it on your Mac\" links of the site point to a missing ${EMUZIP}"
fi

FILES=$(find "${HTML}" -type f | wc -l | tr -d ' ')
SIZE=$(du -sh "${HTML}" | cut -f1)
echo "Generated docs/html: ${FILES} files, ${SIZE}, ${EXPAGES} app pages"

# archive
if [ ${ZIP} -eq 1 ]; then
  command -v zip >/dev/null 2>&1 || fail "'zip' not found"
  mkdir -p "${ROOT}/build_docs"
  ARCHIVE="${ROOT}/build_docs/fabgl-docs-${VERSION}.zip"
  rm -f "${ARCHIVE}"
  ( cd "${HTML}" && zip -qr "${ARCHIVE}" . ) || fail "cannot create ${ARCHIVE}"
  echo "Archive: build_docs/$(basename "${ARCHIVE}") ($(du -h "${ARCHIVE}" | cut -f1))"
fi

echo
echo "Ready: upload the content of docs/html to the root of www.fabglib.org"

# local preview
if [ ${SERVE} -eq 1 ]; then
  echo "Serving docs/html on http://localhost:8000 (Ctrl+C to stop)"
  cd "${HTML}" && exec python3 -m http.server 8000
fi
