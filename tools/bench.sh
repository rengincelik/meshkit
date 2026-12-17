#!/usr/bin/env bash
# Birden cok STL icin benchmark tablosu uretir (her dosya ayri surecte, boylece bellek zirvesi
# dosyaya ozeldir).
#   tools/bench.sh build/meshbench data/bench/*.stl
set -euo pipefail

if [ "$#" -lt 2 ]; then
  echo "usage: $0 <meshbench binary> <file.stl>..." >&2
  exit 2
fi

bin="$1"
shift
"$bin" --header
for f in "$@"; do
  "$bin" "$f" --row
done
