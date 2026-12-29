#!/usr/bin/env bash
# Builds the Report PDFs: spec (≤12 pages), report (≤4 pages), ledger (1 page).
#
# Usage, from anywhere:
#   bash Report/build.sh            # all three
#   bash Report/build.sh spec       # one of: spec, report, ledger
#
# latexmk keeps every intermediate in <doc>/build/ (ignored by the repo's **/build/ rule);
# only the final PDF is copied next to its .tex. The page caps are checked after each build.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
declare -A CAP=([spec]=12 [report]=4 [ledger]=1)
DOCS=("${@:-spec report ledger}")
read -r -a DOCS <<< "${DOCS[*]}"

for doc in "${DOCS[@]}"; do
  # Compile in the document's folder so ../common paths resolve
  cd "$ROOT/$doc"
  latexmk -pdf -interaction=nonstopmode -halt-on-error -outdir=build "$doc.tex" >/dev/null
  cp "build/$doc.pdf" "$doc.pdf"

  # Page cap and leftover warnings
  pages=$(pdfinfo "$doc.pdf" | awk '/^Pages:/ {print $2}')
  status="ok"
  [[ "$pages" -le "${CAP[$doc]}" ]] || status="OVER CAP"
  undef=$(grep -c "undefined" "build/$doc.log" || true)
  echo "$doc: $pages/${CAP[$doc]} pages, $status, undefined refs: $undef"
done
