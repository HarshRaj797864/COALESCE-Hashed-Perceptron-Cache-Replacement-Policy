#!/usr/bin/env bash
# Exact test: the coherence counters must hit hand-computed counts on tiny 4-core traces, at private_coherence 0, 1 and 2. Needs ~16 GB of temporary space.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
S="$ROOT/simulator"
BIN="${BIN:-$S/bin/champsim}"
GEN="$ROOT/bench/policy_sanity/coherence_exact_traces.py"
ONLY="${ONLY:-order pingpong upgrade upgrade_l2 forward storm wb_control wb_evict silent_own sync_pingpong sync_barrier sync_storepp mx_handover mx_handover_rec mx_excl mx_cond mx_cond_rec mx_lockword mx_lockword_req mx_handover_req mx_excl_req}"
LEVELS="${LEVELS:-0 1 2}"
LEAD="${LEAD:-}"
LEADOPT=""; [ -n "$LEAD" ] && LEADOPT="--sync-lead-limit $LEAD"
JOBS="${JOBS:-$(nproc)}"
[ -x "$BIN" ] || { echo "no binary at $BIN"; exit 2; }
if [ -n "${LOGDIR:-}" ]; then W="$LOGDIR"; mkdir -p "$W" || exit 2; else W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT; fi

expected() {
  case "$1:$2" in
    order:0)                 echo "100 200 100 200 100 150 100 0 0 0 0" ;;
    order:[12])              echo "100 200 100 150 100 150 100 0 0 0 300" ;;
    order_private:*)         echo "0 0 0 0 0 0 100 0 0 0 0" ;;
    pingpong:0)              echo "50 50 50 50 50 50 200 0 0 0 0" ;;
    pingpong:[12])           echo "150 150 150 150 150 150 200 0 0 0 300" ;;
    upgrade:[01])            echo "0 0 0 0 0 0 100 0 0 0 0" ;;
    upgrade:2)               echo "0 0 0 0 0 0 100 0 100 100 200" ;;
    upgrade_l2:[01])         echo "0 0 0 0 0 0 50 0 0 0 0" ;;
    upgrade_l2:2)            echo "0 0 0 0 0 0 50 0 50 50 100" ;;
    forward:*)               echo "0 0 0 0 0 0 50 50 0 0 0" ;;
    wb_control:0)            echo "- - 8 8 8 8 16 0 0 0 0" ;;
    wb_control:[12])         echo "- - 8 8 8 8 16 0 0 0 16" ;;
    wb_evict:*)              echo "- - 0 0 0 0 16 0 0 0 0" ;;
    silent_own:0)            echo "- - 2 2 0 0 10 0 0 0 0 0 0 0 0 0 0" ;;
    silent_own:1)            echo "- - 2 2 0 0 10 0 0 0 2 0 0 0 0 0 0" ;;
    silent_own:2)            echo "- - 2 2 0 0 10 0 0 0 2 2 2 0 4 2 2" ;;
    sync_pingpong:0)         echo "50 50 50 50 50 50 200 0 0 0 0" ;;
    sync_pingpong:[12])      echo "150 150 150 150 150 150 200 0 0 0 300" ;;
    sync_storepp:0)          echo "50 50 50 50 50 50 0 0 0 0 0" ;;
    sync_storepp:[12])       echo "150 150 150 150 150 150 0 0 0 0 300" ;;
    sync_barrier:0)          echo "50 50 50 50 50 50 50 0 0 0 0" ;;
    sync_barrier:[12])       echo "50 50 50 50 50 50 50 0 0 0 100" ;;
    offchip:*)               echo "0 0 0 0 4 4 4 0 0 0 0 0 0 0" ;;
    offchip_control:0)       echo "- - 4 4 4 4 4 0 0 0 0 4 4 0" ;;
    offchip_control:[12])    echo "- - 4 4 4 4 4 0 0 0 8 4 4 0" ;;
    llc_out:0|llc_out_reread:0) echo "0 0 4 4 4 4 4 0 0 0 0 4 4 0 0 0 0" ;;
    llc_out:[12]|llc_out_reread:[12]) echo "0 0 4 4 4 4 4 0 0 0 8 4 4 0 0 0 0" ;;
    llc_out_store:[01])      echo "0 0 0 0 0 0 2 0 0 0 0 0 0 0 0 0 0" ;;
    llc_out_store:2)         echo "0 0 0 0 0 0 2 0 2 2 4 0 0 2 0 0 0" ;;
    mx_handover:0)           echo "50 50 50 50 50 50 200 0 0 0 0" ;;
    mx_handover:[12])        echo "50 50 50 50 50 50 200 0 0 0 100" ;;
    mx_handover_rec:0)       echo "50 50 50 50 50 50 200 0 0 0 0" ;;
    mx_handover_rec:[12])    echo "150 150 150 150 150 150 200 0 0 0 300" ;;
    mx_excl:0)               echo "3 6 3 6 3 3 400 0 0 0 0" ;;
    mx_excl:[12])            echo "199 594 199 199 199 199 400 0 0 0 398" ;;
    mx_cond:0|mx_cond_rec:0) echo "- - 50 150 50 150 50 0 0 0 0" ;;
    mx_cond:[12]|mx_cond_rec:[12]) echo "- - 50 150 50 150 50 0 0 0 300" ;;
    mx_lockword:0|mx_lockword_req:0) echo "1 1 1 1 1 1 200 0 0 0 0" ;;
    mx_lockword:[12])        echo "99 99 99 99 99 99 200 0 0 0 198" ;;
    mx_lockword_req:[12])    echo "297 297 297 297 297 297 200 0 0 0 594" ;;
    mx_handover_req:*)       expected mx_handover "$2" ;;
    mx_excl_req:*)           echo "- - - - - - 400 0 - - -" ;;
    *) echo "NONE" ;;
  esac
}

INCL=0; case "${COHERENCE_INCLUSIVE_VIEW:-}" in ""|0) ;; *) INCL=1 ;; esac
incl_expected() {
  [ "$2" = 2 ] || { echo "- - - - -"; return; }
  local v1e v1s g5e g5c g5u
  read -r v1e v1s _ _ _ _ _ _ _ _ _ g5e g5c g5u _ <<< "$3"
  case "$1" in
    llc_out)        echo "0 0 0 0 0" ;;
    llc_out_reread) echo "4 4 0 0 0" ;;
    llc_out_store)  echo "0 0 2 2 0" ;;
    offchip_control|wb_control) echo "$v1e $v1s 0 0 $g5u" ;;
    *)              echo "$g5e $g5c 0 0 $g5u" ;;
  esac
}
incl_ok() {
  local c="${1%%,*}" want w g i=1 ok=1
  gi=""
  if [ "$INCL" = 0 ]; then
    [ "$(grep -c 'GEM5-INCLUSIVE' "$2")" = 0 ] || { echo "        GEM5-INCLUSIVE lines with COHERENCE_INCLUSIVE_VIEW unset"; return 1; }
    return 0
  fi
  gi=$(awk '/^Region of Interest Statistics/ { r = 1 } !r { next }
    /^LLC COHERENCE DIR RFO GEM5-INCLUSIVE EVENTS:/ { a = $NF }  /^LLC COHERENCE DIR RFO GEM5-INCLUSIVE CORES:/ { b = $NF }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR GONE-STORE GEM5-INCLUSIVE EVENTS:/ { c += $NF; n++ }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR GONE-STORE GEM5-INCLUSIVE CORES:/  { d += $NF }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR UPGRADE GEM5-INCLUSIVE EVENTS:/    { e += $NF }
    /^LLC COHERENCE DIR GEM5-INCLUSIVE GONE WITHOUT COPY:/ { w = $NF }
    END { if (a == "" || b == "" || w == "" || n != 12) print "MISSING"; else print a, b, c, d, e, w }' "$2")
  [ "$gi" != MISSING ] || { echo "        the inclusive view's lines are missing (COHERENCE_INCLUSIVE_VIEW is set)"; return 1; }
  want="$(incl_expected "$c" "$3" "$got") 0"
  for w in $want; do
    g=$(echo "$gi" | cut -d' ' -f$i); i=$((i + 1))
    [ "$w" = - ] || [ "$w" = "$g" ] || ok=0
  done
  [ "$ok" = 1 ] || echo "        inclusive view (gie gic gse gsc giu gwc): got $gi, want $want"
  [ "$ok" = 1 ]
}

fail=0
read_log() {
  local label="$1" log="$2" roi
  grep -q 'ChampSim completed all CPUs' "$log" || { echo "FAIL  $label: the run did not complete"; tail -3 "$log" | sed 's/^/        /'; return 1; }
  [ "$(grep -c 'Reached end of trace' "$log")" = 0 ] || { echo "FAIL  $label: a trace WRAPPED -- lengthen its tail (coherence_exact_traces.py)"; return 1; }
  roi=$(awk '/^Region of Interest Statistics/ { r = 1 } r' "$log")
  got=$(echo "$roi" | awk '
    /^LLC COHERENCE RFO-HIT OTHER-SHARER EVENTS:/      { a = $NF }  /^LLC COHERENCE RFO-HIT OTHER SHARERS:/           { b = $NF }
    /^LLC COHERENCE DIR RFO PRESENCE-OTHER EVENTS:/    { c = $NF }  /^LLC COHERENCE DIR RFO PRESENCE-OTHER CORES:/    { d = $NF }
    /^LLC COHERENCE DIR RFO PROTOCOL-OTHER EVENTS:/    { e = $NF }  /^LLC COHERENCE DIR RFO PROTOCOL-OTHER CORES:/    { f = $NF }
    /^CPU [0-9]+ RMW LOADS ISSUED AS RFO:/             { g += $NF; n++ }
    /^CPU [0-9]+ RMW LOADS FORWARDED FROM THE STORE QUEUE:/ { h += $NF; m++ }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR UPGRADE EVENTS:/      { ue += $NF; k++ }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR UPGRADE OTHER CORES:/ { uc += $NF }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR COPIES INVALIDATED:/  { iv += $NF }
    /^LLC COHERENCE DIR RFO GEM5-RULE EVENTS:/                    { ge = $NF }  /^LLC COHERENCE DIR RFO GEM5-RULE CORES:/ { gc = $NF }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR UPGRADE GEM5-RULE EVENTS:/ { gu += $NF }
    /^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR GEM5-RULE SILENT RE-LISTINGS:/ { sr += $NF; q++ }
    /^LLC COHERENCE DIR VIEW-ORDER VIOLATIONS:/                   { vo = $NF }
    /^LLC COHERENCE DIR VIEW-ORDER LINES BY SILENT RE-LISTING:/   { vb = $NF }
    END { if (a == "" || c == "" || e == "" || ge == "" || vb == "" || !n || !m || !k || !q) print "MISSING"; else print a, b, c, d, e, f, g, h, ue, uc, iv, ge, gc, gu + 0, sr + 0, vo, vb }')
  [ "$got" != MISSING ] || { echo "FAIL  $label: a counter line is missing -- was the binary built from an older version of this tree?"; return 1; }
  chk=$(echo "$roi" | awk '/^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR SELF-CHECK MISMATCHES:/ { s += $NF; n++ } END { print (n ? s : "MISSING") }')
  reg=$(echo "$roi" | awk '/^LLC COHERENCE DIR PRIVATE CACHES REGISTERED:/ { print $NF }')
  viol=$(echo "$roi" | awk '/^LLC COHERENCE DIR STALE-HOLDER VIOLATIONS:/ { print $NF }')
  vord=$(echo "$roi" | awk '/^LLC COHERENCE DIR VIEW-ORDER VIOLATIONS:/ { print $NF }')
  vun=$(echo "$roi" | awk '/^LLC COHERENCE DIR VIEW-ORDER VIOLATIONS UNEXPLAINED:/ { print $NF }')
  stf=$(echo "$roi" | awk '/^cpu[0-9]+_(L1I|L1D|L2C) COHERENCE DIR STALE FILLS DROPPED:/ { s += $NF } END { print s + 0 }')
  ul2=$(echo "$roi" | awk '/^cpu[0-9]+_L2C COHERENCE DIR UPGRADE EVENTS:/ { s += $NF } END { print s + 0 }')
  wb=$(echo "$roi" | awk '/^cpu[0-9]+->LLC WRITE / { s += $4 } END { print s + 0 }')
  lvl=$(awk '/^PRIVATE-CACHE COHERENCE LEVEL:/ { print $NF }' "$log")
  first=$(awk '/^LLC COHERENCE DIR RFO PROTOCOL-OTHER EVENTS:/ { print $NF; exit }' "$log")
  return 0
}
common_ok() {
  local ok=1
  [ "$chk" = 0 ] || { ok=0; echo "        self-check mismatches: $chk"; }
  [ "$reg" = 12 ] || { ok=0; echo "        private caches registered: $reg, not 12"; }
  [ "$viol" = 0 ] || { ok=0; echo "        stale-holder violations: $viol"; }
  [ "$vun" = 0 ] || { ok=0; echo "        view-order violations unexplained: $vun"; }
  [ "$lvl" = "$1" ] || { ok=0; echo "        the log says level '$lvl', asked for $1"; }
  [ "$first" = "$(echo "$got" | cut -d' ' -f5)" ] || { ok=0; echo "        first-block protocol events $first differ from the ROI block"; }
  [ "$ok" = 1 ]
}

judge() {
  local label="$1" log="$2" level="$3" want="$4" minwb="${5:-}" got chk reg viol vord vun lvl wb stf ul2 first gi
  read_log "$label" "$log" "$level" || { fail=1; return; }
  [ "$(echo $want | wc -w)" = 11 ] && want="$want $(echo $want | cut -d' ' -f5,6,9)"
  [ "$(echo $want | wc -w)" = 14 ] && want="$want 0 0 0"
  local ok=1 i=1 w g
  for w in $want; do
    g=$(echo "$got" | cut -d' ' -f$i); i=$((i + 1))
    [ "$w" = - ] || [ "$w" = "$g" ] || ok=0
  done
  common_ok "$level" || ok=0
  incl_ok "$label" "$log" "$level" || ok=0
  [ -z "$minwb" ] || [ "$wb" -ge "$minwb" ] || ok=0
  [ "$level" != 0 ] || [ "$stf" = 0 ] || { ok=0; echo "        stale fills dropped at level 0: $stf"; }
  case "$label" in upgrade_l2*) [ "$ul2" = "$(echo "$got" | cut -d' ' -f9)" ] || { ok=0; echo "        upgrades seen in an L2C: $ul2"; } ;; esac
  local mx; mx=$(grep '^SYNC MUTEX ORDER:' "$log")
  case "$label" in
    mx_*_rec*) echo "$mx" | grep -q '^SYNC MUTEX ORDER: recorded ' || { ok=0; echo "        mutex order line: '$mx', want recorded"; } ;;
    mx_*)      echo "$mx" | grep -q '^SYNC MUTEX ORDER: timing .*releases of a mutex not held 0)' || { ok=0; echo "        mutex order line: '$mx', want timing, 0 releases not held"; } ;;
    *)         [ -z "$mx" ] || { ok=0; echo "        a mutex line on traces without mutex records: '$mx'"; } ;;
  esac
  local wa wwant=""
  wa=$(awk '/^CPU [0-9]+ MUTEX WAITED ACQUIRES:/ { n++; c += $8; o += $10; y += $12; wc += $15; wo += $17 }
            END { if (n) print c, o, y, wc, wo, n }' "$log")
  case "$label" in
    mx_*_rec*)      wwant="0 0" ;;
    mx_excl,*)      wwant="199 0" ;;
    mx_handover,*|mx_handover_req,*) wwant="0 198" ;;
    mx_excl_req,*)  wwant="199 0" ;;
    mx_lockword,*|mx_lockword_req,*) wwant="99 0" ;;
    mx_cond,*)      wwant="-" ;;
  esac
  case "$label" in
    mx_*) local na; na=$(grep -c '^CPU [0-9]* MUTEX ACQUIRES:' "$log")
          [ -n "$wa" ] && [ "$(echo "$wa" | cut -d' ' -f6)" = "$na" ] || { ok=0; echo "        waited-acquire lines: '$wa', want one per MUTEX ACQUIRES line ($na)"; }
          [ "$wwant" = - ] || [ "$(echo "$wa" | cut -d' ' -f1,2)" = "$wwant" ] || { ok=0; echo "        waited acquires (measured contended, own): $(echo "$wa" | cut -d' ' -f1,2), want $wwant"; }
          [ "$wwant" = - ] || [ "$(echo "$wa" | cut -d' ' -f4,5)" = "0 0" ] || { ok=0; echo "        waited acquires in warm-up at warm-up 0: $(echo "$wa" | cut -d' ' -f4,5)"; } ;;
    *)    [ -z "$wa" ] || { ok=0; echo "        a waited-acquire line on traces without mutex records: '$wa'"; } ;;
  esac
  local lw lwant="" lmode; lmode=$(grep -c '^SYNC LOCK WORD: request$' "$log")
  lw=$(awk '/^CPU [0-9]+ LOCK-WORD REQUESTS:/ { n++; m += $6; w += $8 } END { if (n) print m, w, n }' "$log")
  case "$label" in
    mx_lockword_req,*) lwant="99 0" ;;
    mx_handover_req,*) lwant="0 0" ;;
    mx_excl_req,*)     lwant="199 0" ;;
  esac
  if [ -n "$lwant" ]; then
    [ "$lmode" = 1 ] || { ok=0; echo "        no 'SYNC LOCK WORD: request' line"; }
    [ -n "$lw" ] && [ "$(echo "$lw" | cut -d' ' -f1,2)" = "$lwant" ] || { ok=0; echo "        lock-word requests (measured, warm-up, lines): '$lw', want $lwant"; }
  else
    [ "$lmode" = 0 ] && [ -z "$lw" ] || { ok=0; echo "        a lock-word line without sync_lock_word request: mode lines $lmode, requests '$lw'"; }
  fi
  if [ -n "$LEAD" ]; then
    [ "$(grep -c "^SYNC LEAD LIMIT: $LEAD instructions\$" "$log")" = 1 ] || { ok=0; echo "        no single 'SYNC LEAD LIMIT: $LEAD instructions' line"; }
  else
    [ "$(grep -c 'LEAD LIMIT\|LEAD HOLDS' "$log")" = 0 ] || { ok=0; echo "        a lead-limit line without LEAD"; }
  fi
  local ysplit=""
  case "$label" in
    mx_excl_req,*)
      local ywant; ywant=$(expected mx_excl "$level" | cut -d' ' -f3-6)
      ysplit=$(awk -v y="$(printf '%x' $((0x50000000 >> 6)))" -v m="$(printf '%x' $((0x7F000040 >> 6)))" '
        function bits(h,   x, n) { x = strtonum("0x" h); n = 0; while (x) { n += x % 2; x = int(x / 2) } return n }
        $1 == "G" && $2 == "LLC" && $4 == "0" { k = ($8 == y) ? "y" : ($8 == m) ? "m" : "o"; p = bits($11); r = bits($12)
                                               if (r > 0) { pe[k]++; pc[k] += r }  if (p > 0) { te[k]++; tc[k] += p } }
        END { printf "Y %d %d %d %d M %d %d %d %d other %d", pe["y"], pc["y"], te["y"], tc["y"], pe["m"], pc["m"], te["m"], tc["m"], pe["o"] + te["o"] }' "${log%.log}.events")
      [ "$(echo "$ysplit" | cut -d' ' -f2-5)" = "$ywant" ] || { ok=0; echo "        Y's events (pre prc pte ptc) from the event log: '$ysplit', want Y $ywant"; }
      [ "$(echo "$ysplit" | awk '{ print $NF }')" = 0 ] || { ok=0; echo "        events on a line neither Y nor M: '$ysplit'"; } ;;
  esac
  if [ "$ok" = 1 ]; then printf 'ok    %-22s %s   self-check %s, registered %s, stale-holders %s%s%s%s%s%s\n' "$label" "$got" "$chk" "$reg" "$viol" "${minwb:+, LLC writebacks $wb}" "${wa:+, waited (c o cyc; wc wo; lines) $wa}" "${lw:+, lock-word requests (m w; lines) $lw}" "${ysplit:+, by line: $ysplit}" "${gi:+, inclusive (gie gic gse gsc giu gwc) $gi}"
  else printf 'FAIL  %-22s got  %s   self-check %s, registered %s, stale-holders %s, LLC writebacks %s\n      %-22s want %s%s\n' "$label" "$got" "$chk" "$reg" "$viol" "$wb" "" "$want" "${minwb:+   (LLC writebacks >= $minwb)}"; fail=1; fi
}

judge_storm() {
  local label="$1" log="$2" level="$3" got chk reg viol vord vun lvl wb stf ul2 first pte rmwfwd ok=1 gi
  read_log "$label" "$log" "$level" || { fail=1; return; }
  pte=$(echo "$got" | cut -d' ' -f5); rmwfwd=$(echo "$got" | cut -d' ' -f7,8)
  common_ok "$level" || ok=0
  incl_ok "$label" "$log" "$level" || ok=0
  [ "$vord" = 0 ] || { ok=0; echo "        view-order violations: $vord"; }
  [ "$rmwfwd" = "200 0" ] || { ok=0; echo "        RMW loads issued, forwarded: $rmwfwd, not 200 0"; }
  [ "$(echo "$got" | cut -d' ' -f12)" -le "$pte" ] || { ok=0; echo "        gem5-rule events above the protocol view's"; }
  if [ "$level" = 0 ]; then
    [ "$pte" = 150 ] || { ok=0; echo "        protocol events $pte, not exactly 150"; }
    [ "$stf" = 0 ] || { ok=0; echo "        stale fills dropped at level 0: $stf"; }
  else
    [ "$pte" -ge 150 ] || { ok=0; echo "        protocol events $pte, below 150"; }
    [ "$stf" -gt 0 ] || { ok=0; echo "        no stale fill was dropped: the rule did not run"; }
  fi
  if [ "$ok" = 1 ]; then printf 'ok    %-22s protocol events %s, stale fills dropped %s   self-check %s, registered %s, stale-holders %s%s\n' "$label" "$pte" "$stf" "$chk" "$reg" "$viol" "${gi:+, inclusive (gie gic gse gsc giu gwc) $gi}"
  else printf 'FAIL  %-22s got  %s   stale fills %s\n' "$label" "$got" "$stf"; fail=1; fi
}

for L in $LEVELS; do
  case "$L" in 0|1|2) ;; *) echo "LEVELS: '$L' is not 0, 1 or 2"; exit 2 ;; esac
  "$S/scripts/make_config.py" --policy lru --cores 4 --regime shared  --private-coherence "$L" $LEADOPT -o "$W/shared$L.json"  >/dev/null || exit 2
  "$S/scripts/make_config.py" --policy lru --cores 4 --regime private --private-coherence "$L" $LEADOPT -o "$W/private$L.json" >/dev/null || exit 2
  "$S/scripts/make_config.py" --policy lru --cores 4 --regime shared  --private-coherence "$L" --sync-mutex-order recorded $LEADOPT -o "$W/sharedrec$L.json" >/dev/null || exit 2
  "$S/scripts/make_config.py" --policy lru --cores 4 --regime shared  --private-coherence "$L" --sync-lock-word request $LEADOPT -o "$W/sharedreq$L.json" >/dev/null || exit 2
done
echo "binary: $BIN"
[ -z "$LEAD" ] || echo "sync_lead_limit: $LEAD (a diagnostic)"
echo "columns: v1e v1s pre prc pte ptc rmw fwd upe upc inv g5e g5c g5u sre vord vbs"
[ "$INCL" = 0 ] || echo "COHERENCE_INCLUSIVE_VIEW set: the gem5-inclusive view (gie gic gse gsc giu gwc) is judged too"
pids=""
for c in $ONLY; do
  g="${c%_rec}"; g="${g%_req}"; mkdir -p "$W/$c"
  n=$(python3 "$GEN" "$g" "$W/$c") || { echo "trace generation failed for $c"; exit 2; }
  for L in $LEVELS; do
    for rg in shared $( [ "$c" = order ] && echo private ); do
      cfg="$W/$rg$L.json"; case "$c" in *_rec) cfg="$W/${rg}rec$L.json" ;; *_req) cfg="$W/${rg}req$L.json" ;; esac
      while [ "$(jobs -rp | wc -l)" -ge "$JOBS" ]; do sleep 1; done
      [ "$c" = mx_excl_req ] && export COHERENCE_EVENT_LOG="$W/${c}_${rg}_$L.events" || unset COHERENCE_EVENT_LOG
      "$BIN" --config "$cfg" --warmup-instructions 0 --simulation-instructions "$n" \
        "$W/$c/${g}0.champsimtrace" "$W/$c/${g}1.champsimtrace" "$W/$c/${g}2.champsimtrace" "$W/$c/${g}3.champsimtrace" > "$W/${c}_${rg}_$L.log" 2>&1 &
      pids="$pids $!"
    done
  done
done
wait $pids 2>/dev/null
for c in $ONLY; do
  for L in $LEVELS; do
    case "$c" in
      order)    judge "order, shared, L$L"  "$W/order_shared_$L.log"  "$L" "$(expected order "$L")"
                judge "order, private, L$L" "$W/order_private_$L.log" "$L" "$(expected order_private "$L")" ;;
      storm)    judge_storm "storm, L$L" "$W/storm_shared_$L.log" "$L" ;;
      wb_evict) judge "wb_evict, L$L" "$W/wb_evict_shared_$L.log" "$L" "$(expected wb_evict "$L")" 8 ;;
      *)        want=$(expected "$c" "$L"); [ "$want" != NONE ] || { echo "no expectation for case '$c'"; exit 2; }
                judge "$c, L$L" "$W/${c}_shared_$L.log" "$L" "$want" ;;
    esac
  done
done
if [ "$fail" = 0 ]; then echo "PASS: every counter matches its hand count, at level(s) $LEVELS."; else echo "FAILED."; [ -n "${KEEP:-}" ] && { trap - EXIT; echo "logs kept in $W"; }; exit 1; fi
