#!/usr/bin/env bash
set -euo pipefail

if [[ $# -ne 1 ]]; then
    echo "usage: $0 http://DELL_SERVER:8000" >&2
    exit 2
fi
url_prefix=${1%/}
if [[ ! $url_prefix =~ ^http://[^/[:space:]#@]+(:[0-9]+)?(/[^[:space:]#@]*)?$ ]]; then
    echo "the URL prefix must be a plain http:// URL" >&2
    exit 2
fi

source_dir=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
work=${MONICA_UPDATE_HOME:-$HOME/monica-update}
mkdir -p "$work/incoming" "$work/releases/empty" "$work/state" "$work/work"
install -m 755 "$source_dir/publish_monica_update.sh" "$work/publish_monica_update.sh"
if [[ ! -f $work/update-key ]]; then
    (umask 077 && openssl rand -hex 32 >"$work/update-key")
    echo "generated a new wireless-update HMAC key in $work/update-key"
fi
chmod 600 "$work/update-key"
if [[ ! -e $work/current ]]; then
    ln -s "$work/releases/empty" "$work/current"
fi
(umask 077 && cat >"$work/environment.new" <<ENVEOF
MONICA_UPDATE_HOME=$work
MONICA_URL_PREFIX=$url_prefix
PATH=$HOME/.local/bin:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
ENVEOF
)
mv "$work/environment.new" "$work/environment"

unit_dir=$HOME/.config/systemd/user
mkdir -p "$unit_dir"
cp "$source_dir/monica-update-server.service" "$unit_dir/"
cp "$source_dir/monica-update-publish.service" "$unit_dir/"
cp "$source_dir/monica-update-publish.timer" "$unit_dir/"
systemctl --user daemon-reload
systemctl --user enable --now monica-update-server.service monica-update-publish.timer
systemctl --user start monica-update-publish.service || true

echo "Monica update server installed. Put private deck updates in $work/incoming/deck.bin."
