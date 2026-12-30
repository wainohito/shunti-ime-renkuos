#!/bin/sh
# Downloads the clean dictionary and the S9 model (77 MB) into data/ and checks
# all data files against data/SHA256SUMS.
set -e
cd "$(dirname "$0")/data"
url=https://github.com/shuntilettuce/Japanese-IME-for-HarmonyOS-next/releases/download/shuntelligence-open-v2
for f in kkc_lex_clean.bin shuntelligence-open-S9.bin; do
	[ -f $f ] || { curl -fL -o $f.part $url/$f && mv $f.part $f; }
done
sha256sum -c SHA256SUMS
