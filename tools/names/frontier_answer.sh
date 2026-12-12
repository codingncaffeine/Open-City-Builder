#!/bin/bash
# tools/names/frontier_answer.sh WIN ANSWER "EVIDENCE" [COMMIT]: one row into re/names/frontier-answers.tsv (phase 18), replacing
# an earlier row of the same WIN. ANSWER: wired | event | faithful | replaced | unreachable (tools/names/frontier_answers.py).
F="$(dirname "$0")/../../re/names/frontier-answers.tsv"
case "$2" in wired|event|faithful|replaced|unreachable) ;; *) echo "answer must be wired/event/faithful/replaced/unreachable" >&2; exit 1;; esac
[ -n "$3" ] || { echo "evidence needed" >&2; exit 1; }
[ -f "$F" ] || printf 'win\tanswer\tWindows evidence\tcommit\n' > "$F"
grep -v -P "^$1\t" "$F" > "$F.tmp"; mv "$F.tmp" "$F"
printf '%s\t%s\t%s\t%s\n' "$1" "$2" "$3" "${4:--}" >> "$F"
