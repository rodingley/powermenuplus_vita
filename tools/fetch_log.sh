#!/bin/sh
# make log: with VitaShell's FTP on (SELECT), the plugin's log, into build/.
# With its USB mode on and the Vita plugged in, the screenshots taken since the
# last time, into build/screenshots: over FTP the Vita takes over a second for
# each of its 100 screenshot folders, over USB under a second for all of them.
# If there is a VitaInbox folder beside this project's, for several projects
# tested at once, every new screenshot goes in there, and those taken since the
# last make send are copied into build/screenshots. Each is deleted from the
# Vita once its copy on the computer is the same, byte for byte.
# usage: fetch_log.sh <Vita IP> <build folder>
ip="$1"
out="$2"
base="ftp://$ip:1337"
lim="--connect-timeout 10 --max-time 60"

card=""
for dir in "${VOLUMES:-/Volumes}"/*/picture/SCREENSHOT; do [ -d "$dir" ] && card="$dir"; done
if [ -z "$card" ]; then

curl $lim --fail -sS -o "$out/PowerMenuPlus_log.txt" "$base/ur0:/tai/PowerMenuPlus_log.txt" || {
    echo "Couldn't reach the Vita at $ip: is VitaShell's FTP on (SELECT)?"
    exit 1
}
echo "Log: build/PowerMenuPlus_log.txt"
# The boot before's log too (there is none the first time).
curl $lim --fail -sS -o "$out/PowerMenuPlus_log_prev.txt" "$base/ur0:/tai/PowerMenuPlus_log_prev.txt" 2>/dev/null
# Files on the Vita to delete, one path a line (ux0:..., ur0:...), listed in
# build/vita_delete.txt: deleted, then the list is emptied.
if [ -s "$out/vita_delete.txt" ]; then
    while IFS= read -r path; do
        [ -n "$path" ] || continue
        dev="${path%%:*}"
        rest="${path#*:}"
        if curl $lim --fail -sS -o /dev/null -Q "DELE /$dev:/${rest#/}" "$base/"; then
            echo "Deleted $path from the Vita"
        else
            echo "Couldn't delete $path"
        fi
    done < "$out/vita_delete.txt"
    : > "$out/vita_delete.txt"
fi
# What is in ur0:tai, so test files nobody needs can be found
# (after the deletes, so it shows they are gone).
{
    echo "ur0:tai"
    curl $lim -sS "$base/ur0:/tai/"
    echo "ur0:tai/config.txt"
    curl $lim -sS "$base/ur0:/tai/config.txt"
} | tr -d '\r' > "$out/vita_files.txt"
echo "Took any screenshots? In VitaShell turn FTP off and USB mode on, plug the Vita in, then make log again."
exit 0
fi

# USB. One is new if it wasn't on the Vita at the last make log
# (build/screenshots/.seen), so one taken with the Vita's date set back counts
# too. Before there is a .seen: today's.
shots="$out/screenshots"
inbox="$(cd "$(dirname "$0")/../.." && pwd)/VitaInbox/screenshots"
sent=$(cat "$out/.sent" 2>/dev/null)
mkdir -p "$shots"
seen="$shots/.seen"
listing="$shots/.listing"
pngs="$shots/.new"
count=0
own=0
failed=0
: > "$pngs"
(cd "$card" && find . -type f ! -name "._*" ! -name ".DS_Store" | sed 's#^\./##') > "$listing" || exit 1
while IFS= read -r path; do
    file="${path##*/}"
    if [ -f "$seen" ]; then
        grep -qxF "$path" "$seen" && continue
    else
        case "$file" in "$(date +%Y-%m-%d)"-*) ;; *) continue ;; esac
    fi
    to="$shots/$file"
    if [ -d "$inbox" ]; then
        mkdir -p "$inbox/${path%/*}"
        to="$inbox/$path"
    fi
    # (a game names all of its own the same: another one there is never replaced)
    first="$to"
    n=1
    while [ -e "$to" ] && ! cmp -s "$card/$path" "$to"; do n=$((n + 1)); to="${first%.*}_$n.${first##*.}"; done
    [ -s "$card/$path" ] || { echo "$file is empty on the Vita: left there"; continue; }
    if cp "$card/$path" "$to" && cmp -s "$card/$path" "$to"; then
        count=$((count + 1))
        # (a game's are named after it: only those named by date can be of this)
        case "$file" in [0-9][0-9][0-9][0-9]-*)
            if [ "$to" != "$shots/$file" ] && ! expr "${file%.*}" \< "$sent" > /dev/null; then
                cp "$to" "$shots/$file" && own=$((own + 1))
            fi ;;
        esac
        case "$file" in *.png) [ -f "$shots/$file" ] && echo "$shots/$file" >> "$pngs" ;; esac
        rm -f "$card/$path" || echo "Couldn't delete $file from the Vita"
    else
        failed=$((failed + 1))
        echo "Couldn't copy $file: it is still on the Vita, run make log again"
    fi
done < "$listing"
# What is still on the Vita now, which isn't new next time.
[ "$failed" = 0 ] && (cd "$card" && find . -type f ! -name "._*" ! -name ".DS_Store" | sed 's#^\./##') > "$listing" && mv "$listing" "$seen"
rm -f "$listing" "$shots/.last"
if [ -d "$inbox" ]; then
    echo "$count new screenshot(s) in VitaInbox, $own of them this project's, in build/screenshots (deleted from the Vita)"
else
    echo "$count new screenshot(s) in build/screenshots (deleted from the Vita)"
fi
# The buttons' centring, on each new picture that shows them.
while IFS= read -r png; do python3 -B "$(dirname "$0")/check_centring.py" "$png"; done < "$pngs"
rm -f "$pngs"
echo "Eject the card (vitaeject) before you unplug the Vita."
[ "$failed" = 0 ]
