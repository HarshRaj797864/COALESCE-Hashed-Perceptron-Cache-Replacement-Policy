#!/usr/bin/env bash
# Fails if a replacement module lacks replacement_cache_fill (it would never be told about fills).
set -uo pipefail

cd "$(dirname "$0")/../../simulator/replacement" || exit 2

declare -A EXEMPT=(
  [random]="stateless -- find_victim returns a random way, no per-line state"
)

declare -A TRACKED=()

fail=0
for d in */; do
  p="${d%/}"
  [[ -f "$p/$p.h" ]] || continue

  if grep -q "replacement_cache_fill" "$p/$p.h"; then
    printf '  \033[32mok\033[0m       %s\n' "$p"
  elif [[ -n "${EXEMPT[$p]:-}" ]]; then
    printf '  \033[36mexempt\033[0m   %s  (%s)\n' "$p" "${EXEMPT[$p]}"
  elif [[ -n "${TRACKED[$p]:-}" ]]; then
    printf '  \033[33mtracked\033[0m  %s  (%s)\n' "$p" "${TRACKED[$p]}"
  else
    printf '  \033[31mFAIL\033[0m     %s  -- declares no replacement_cache_fill and is not exempt or tracked\n' "$p"
    fail=1
  fi
done

echo
if [[ $fail -ne 0 ]]; then
  echo "FAIL: a replacement module will never be told about cache fills."
  echo "Declare replacement_cache_fill (empty is fine if insertion is by"
  echo "inheritance -- see replacement/srrip/srrip.h), and remember that adding"
  echo "the hook makes update_replacement_state fire on misses too, where \`way\`"
  echo "is past-the-end. Guard it with \`if (!hit) return;\`."
  exit 1
fi
echo "PASS: every replacement module accounts for its insertion behaviour."
