#!/usr/bin/env bash
# src and assets → artifacts/web, the page that the viewer serves. CMake runs it when the sources changed (target srf_viz_web_page).
#   ./build.sh [pnpm install options, e.g. --offline]
#   ./build.sh --watch      builds again whenever src or assets change, until Ctrl-C
#   ./build.sh --library <folder> [pnpm install options]      the panels of a library: pnpm install and build.mjs in <folder>/viz/web/front
set -euo pipefail
library=
if [ "${1:-}" = --library ]; then library=$(cd "$2" && pwd); shift 2; fi
cd "$(dirname "$0")"
if [ ! -f ../../../../dooboostore-develop/packages/@dooboostore/simple-web-component/src/index.ts ]; then
  echo "[srf-viz] the page is built with SWC from the packages repository, next to srf-viz. Get it with (in $(cd ../../.. && pwd)):" >&2
  echo "  git clone https://github.com/dooboostore-develop/packages.git ../dooboostore-develop/packages" >&2
  exit 1
fi
if [ "${1:-}" = --watch ]; then exec node watch.mjs; fi
if [ -n "$library" ]; then
  cd "$library/viz/web/front"
  pnpm install --frozen-lockfile "$@"
  exec node build.mjs
fi
pnpm install --frozen-lockfile "$@"
wrong=$(node_modules/.bin/tsc --noEmit | grep '^src' || true)   # shortcut: SWC's own sources do not pass strict, only ours are looked at; drop the grep when they do
[ -z "$wrong" ] || { echo "$wrong" >&2; exit 1; }   # artifacts/web stays as it was
node build.mjs
