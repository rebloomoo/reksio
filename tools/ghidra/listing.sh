#!/bin/bash
# listing.sh OUT ADDR... : ghidra's own instruction listing of the functions at ADDR (an export
# thunk is followed to its body), from the saved headless project, opened read-only.
# GHIDRA (default ~/ghidra_12.1.4_PUBLIC), GHIDRA_PROJECT (default
# ghidra-work next to the repository, project rikn), GHIDRA_PROGRAM (default bloomoodll.dll)
case "${1:-}" in
-h|--help)
    cat <<'EOF'
usage: tools/ghidra/listing.sh OUT ADDR...
ghidra's own instruction listing of the functions at ADDR into OUT (an export thunk is followed
to its body), from the saved headless project opened read-only. ghidra's log goes to OUT.log.
runs DumpListing.java; DumpWords.java beside it is a ghidra script with no wrapper
(-postScript DumpWords.java OUT ADDR:COUNT...).

  -h, --help  this text

environment:
  GHIDRA          ghidra's folder (default ~/ghidra_12.1.4_PUBLIC)
  GHIDRA_PROJECT  the folder of project rikn (default ghidra-work next to the repository)
  GHIDRA_PROGRAM  the program in it (default bloomoodll.dll)

example:
  tools/ghidra/listing.sh /tmp/f.txt 0x10005880 0x10005f38
EOF
    exit 0 ;;
esac
here=$(cd "$(dirname "$0")" && pwd)
out=$1; shift
"${GHIDRA:-$HOME/ghidra_12.1.4_PUBLIC}/support/analyzeHeadless" "${GHIDRA_PROJECT:-$here/../../../ghidra-work}" rikn \
  -process "${GHIDRA_PROGRAM:-bloomoodll.dll}" -noanalysis -readOnly -scriptPath "$here" \
  -postScript DumpListing.java "$out" "$@" > "$out.log" 2>&1
