#!/usr/bin/env bash
# Generate SHA256SUMS and optional GPG detached signatures for release assets.
# Usage: packaging/linux/sign.sh <assets-dir>
set -euo pipefail
DIR="${1:-release-assets}"
cd "$DIR"
rm -f SHA256SUMS SHA256SUMS.asc ./*.asc
mapfile -t FILES < <(find . -maxdepth 1 -type f ! -name 'SHA256SUMS*' ! -name '*.asc' -printf '%f\n' | sort)
if [ "${#FILES[@]}" -eq 0 ]; then
  echo "No release assets found in $DIR" >&2
  exit 1
fi
sha256sum "${FILES[@]}" > SHA256SUMS
echo "Generated SHA256SUMS for ${#FILES[@]} files"
if [ -n "${GPG_PRIVATE_KEY:-}" ]; then
  export GNUPGHOME="$(mktemp -d)"
  trap 'gpgconf --kill all >/dev/null 2>&1 || true; rm -rf "$GNUPGHOME"' EXIT
  printf '%s' "$GPG_PRIVATE_KEY" | gpg --batch --quiet --import
  GPG_ARGS=(--batch --yes --armor --detach-sign)
  if [ -n "${GPG_PASSPHRASE:-}" ]; then
    GPG_ARGS+=(--pinentry-mode loopback --passphrase "$GPG_PASSPHRASE")
  fi
  for f in "${FILES[@]}" SHA256SUMS; do
    gpg "${GPG_ARGS[@]}" --output "$f.asc" "$f"
  done
  echo "GPG signatures created for ${#FILES[@]} assets and SHA256SUMS"
else
  echo "GPG_PRIVATE_KEY not configured; skipped GPG signatures"
fi
