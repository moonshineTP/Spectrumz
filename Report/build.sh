#!/usr/bin/env bash
# Builds the Report PDFs: prefeasibility (≤6 pages), spec (≤12 body pages after the roman front matter), report (≤4 pages), ledger (2 pages), work-package (≤2 pages).
#
# Usage, from anywhere:
#   bash Report/build.sh            # all five
#   bash Report/build.sh spec       # one of: prefeasibility, spec, report, ledger, work-package
#
# latexmk keeps every intermediate in <doc>/build/ (ignored by the repo's **/build/ rule);
# only the final PDF is copied next to its .tex. The page caps are checked after each build.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
declare -A CAP=([prefeasibility]=6 [spec]=12 [report]=4 [ledger]=2 [work-package]=2)
DOCS=("${@:-prefeasibility spec report ledger work-package}")
read -r -a DOCS <<< "${DOCS[*]}"

for doc in "${DOCS[@]}"; do
  # Compile in the document's folder so ../common paths resolve
  cd "$ROOT/$doc"
  latexmk -pdf -interaction=nonstopmode -halt-on-error -outdir=build "$doc.tex" >/dev/null
  cp "build/$doc.pdf" "$doc.pdf"

  # Page cap counts body pages: the number LastPage prints, so roman front matter is excluded
  total=$(pdfinfo "$doc.pdf" | awk '/^Pages:/ {print $2}')
  body=$(grep -o 'LastPage}{{[^}]*}{[0-9]*' "build/$doc.aux" | grep -o '[0-9]*$')
  status="ok"
  [[ "$body" -le "${CAP[$doc]}" ]] || status="OVER CAP"
  undef=$(grep -c "undefined" "build/$doc.log" || true)
  echo "$doc: body $body/${CAP[$doc]} pages ($total in PDF), $status, undefined refs: $undef"
done
