#!/usr/bin/env bash
set -euo pipefail

work=${MONICA_UPDATE_HOME:-$HOME/monica-update}
github_repo=${MONICA_GITHUB_REPO:-theduy3/zectrix-polygot}
workflow=${MONICA_WORKFLOW:-firmware.yml}
artifact=${MONICA_ARTIFACT:-monica-firmware}
url_prefix=${MONICA_URL_PREFIX:?set MONICA_URL_PREFIX, for example http://192.168.1.180:8000}
key_file=${MONICA_UPDATE_KEY_FILE:-$work/update-key}

for command in git gh python3 flock sha256sum; do
    if ! command -v "$command" >/dev/null 2>&1; then
        echo "missing required command: $command" >&2
        exit 2
    fi
done
if [[ ! -f $key_file ]]; then
    echo "missing update key file: $key_file" >&2
    exit 2
fi
key=$(tr -d '[:space:]' <"$key_file")
if [[ ! $key =~ ^[0-9A-Fa-f]{64}$ ]]; then
    echo "update key in $key_file must be 64 hexadecimal characters" >&2
    exit 2
fi

mkdir -p "$work/state" "$work/incoming" "$work/releases" "$work/work"
exec 9>"$work/state/publish.lock"
if ! flock -n 9; then
    echo "another publisher is already running"
    exit 0
fi

repo=$work/repo
if [[ ! -d $repo/.git ]]; then
    git clone "https://github.com/$github_repo.git" "$repo"
fi
git -C "$repo" fetch -q origin main
sha=$(git -C "$repo" rev-parse origin/main)
git -C "$repo" checkout -q --detach "$sha"

input=$sha
deck_args=()
screen_args=()
if [[ -f $work/incoming/deck.bin ]]; then
    python3 - "$work/incoming/deck.bin" <<'PY'
import os
import sys

path = sys.argv[1]
size = os.path.getsize(path)
with open(path, 'rb') as artifact:
    magic = artifact.read(4)
if size < 3140 or size > 0xE00000 or magic not in (b'MON1', b'MON3', b'MON4'):
    raise SystemExit(f'{path} is not a valid Monica deck image')
PY
    deck_sha=$(sha256sum "$work/incoming/deck.bin" | cut -d' ' -f1)
    input="$input/$deck_sha"
    deck_args=(--deck "$work/incoming/deck.bin")
fi
if [[ -f $work/incoming/sleep-screen.rle ]]; then
    size=$(python3 -c 'import os,sys; print(os.path.getsize(sys.argv[1]))' "$work/incoming/sleep-screen.rle")
    if (( size < 1 || size > 16384 )); then
        echo "$work/incoming/sleep-screen.rle is not a valid packed sleep screen" >&2
        exit 1
    fi
    screen_sha=$(sha256sum "$work/incoming/sleep-screen.rle" | cut -d' ' -f1)
    input="$input/$screen_sha"
    screen_args=(--screen "$work/incoming/sleep-screen.rle")
fi

if [[ -f $work/state/published-input && $(cat "$work/state/published-input") == "$input" ]]; then
    echo "already published $input"
    exit 0
fi

if ! gh api "repos/$github_repo/actions/workflows/$workflow" --jq .id >/dev/null 2>&1; then
    echo "workflow $workflow is not yet available in $github_repo"
    exit 0
fi

run_id=$(gh run list --repo "$github_repo" --workflow "$workflow" --branch main --event push \
    --commit "$sha" --status success --limit 1 --json databaseId --jq '.[0].databaseId // empty')
if [[ -z $run_id ]]; then
    if gh run list --repo "$github_repo" --workflow "$workflow" --branch main --event push \
        --commit "$sha" --status failure --limit 1 --json databaseId --jq '.[0].databaseId // empty' | grep -q .; then
        echo "firmware CI failed for $sha" >&2
    else
        echo "waiting for successful firmware CI for $sha"
    fi
    exit 0
fi

temporary=$(mktemp -d "$work/work/download.XXXXXX")
trap 'rm -rf "$temporary"' EXIT
gh run download "$run_id" --repo "$github_repo" --name "$artifact" --dir "$temporary"
if [[ ! -f $temporary/monica.bin ]]; then
    echo "artifact $artifact from run $run_id did not contain monica.bin" >&2
    exit 1
fi
python3 - "$temporary/monica.bin" <<'PY'
import os
import sys

path = sys.argv[1]
size = os.path.getsize(path)
with open(path, 'rb') as artifact:
    magic = artifact.read(1)
if size < 1024 or size > 0xF0000 or magic != b'\xe9':
    raise SystemExit(f'{path} is not a valid ESP32 application image')
PY

last_version=0
if [[ -f $work/state/version ]]; then
    last_version=$(cat "$work/state/version")
fi
version=$(date +%s)
if (( version <= last_version )); then
    version=$((last_version + 1))
fi
release=$work/releases/$version-${sha:0:12}
if [[ -e $release ]]; then
    echo "release directory already exists: $release" >&2
    exit 1
fi

python3 "$repo/deck/make_update_manifest.py" \
    --firmware "$temporary/monica.bin" \
    "${deck_args[@]}" \
    "${screen_args[@]}" \
    --url-prefix "$url_prefix" \
    --key "$key" \
    --version "$version" \
    --output "$release"

next=$work/.current-next
ln -sfn "$release" "$next"
mv -T "$next" "$work/current"
printf '%s\n' "$input" >"$work/state/published-input"
printf '%s\n' "$version" >"$work/state/version"
echo "published $input as version $version from CI run $run_id"
