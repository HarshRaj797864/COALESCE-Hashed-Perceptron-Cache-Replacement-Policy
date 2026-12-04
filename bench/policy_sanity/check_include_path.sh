#!/usr/bin/env bash
# Fails if simulator/absolute.options points outside this tree (headers taken from another checkout).
set -uo pipefail

sim_dir="$(cd "$(dirname "$0")/../../simulator" && pwd)"
opts="$sim_dir/absolute.options"

if [[ ! -f "$opts" ]]; then
  echo "FAIL: $opts does not exist. The build has no include path."
  exit 1
fi

inc_path=$(grep -oE -- '-I[^ ]+' "$opts" | head -1 | sed 's/^-I//')

if [[ -z "$inc_path" ]]; then
  printf '  \033[31mFAIL\033[0m  absolute.options contains no -I path\n'
  exit 1
fi

if [[ "$inc_path" == "$sim_dir/inc" ]]; then
  printf '  \033[32mok\033[0m    headers come from this tree: %s\n' "$inc_path"
  echo
  echo "PASS: the build compiles against simulator/inc."
  exit 0
fi

printf '  \033[31mFAIL\033[0m  the build is using headers from ANOTHER tree:\n'
printf '          %s\n' "$inc_path"
printf '        expected:\n'
printf '          %s/inc\n' "$sim_dir"
echo
echo "Edits to simulator/inc/ are being silently ignored. Regenerate with:"
echo "  cd $sim_dir && printf -- \"-I%s/inc -isystem %s/vcpkg_installed/x64-linux/include\\n\" \"\$PWD\" \"\$PWD\" > absolute.options"
exit 1
