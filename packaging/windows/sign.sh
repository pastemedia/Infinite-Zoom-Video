#!/bin/bash
# A private PKCS#12 and its password file must both live outside the checkout.
set -euo pipefail
if [[ -z "${OMEGA_PFX:-}${OMEGA_PASSWORD_FILE:-}${OMEGA_TIMESTAMP_URL:-}" ]]; then
    echo "Unsigned development artifact: $1"
    exit 0
fi
: "${OMEGA_PFX:?}" "${OMEGA_PASSWORD_FILE:?}" "${OMEGA_TIMESTAMP_URL:?}"
[[ "$OMEGA_TIMESTAMP_URL" == https://* ]]
input=$1
work=$(mktemp -d "$(dirname "$input")/signature-XXXXXX")
trap 'rm -rf -- "$work"' EXIT
output="$work/$(basename "$input")"
osslsigncode sign -pkcs12 "$OMEGA_PFX" -readpass "$OMEGA_PASSWORD_FILE" \
    -n "Omega Infinite Zoom Studio" -h sha256 -ts "$OMEGA_TIMESTAMP_URL" \
    -in "$input" -out "$output"
osslsigncode verify -in "$output"
mv "$output" "$input"
