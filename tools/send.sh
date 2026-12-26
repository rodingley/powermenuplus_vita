#!/bin/sh
# make send: the plugin to the Vita's ur0:tai over VitaShell's FTP, checked by
# its size there; then, only if config.txt doesn't have it yet, its line under
# *main (SceShell's plugins). The Vita's config.txt is kept in
# build/vita_backup first, that one line is all that changes, and the file is
# read back afterwards: if it isn't right, the backup is put back.
# usage: send.sh <Vita IP> <build folder>
ip="$1"
out="$2"
name=PowerMenuPlus.suprx
line="ur0:tai/$name"
tai="ftp://$ip:1337/ur0:/tai"
lim="--connect-timeout 10 --max-time 60"

echo "Sending $name to ur0:tai (FTP)"
curl --fail --progress-bar $lim -T "$out/$name" "$tai/" || {
    echo "NOT SENT: is VitaShell's FTP on (SELECT) at $ip?"
    exit 1
}
want=$(wc -c < "$out/$name" | tr -d ' ')
got=$(curl $lim --fail -sS "$tai/" | tr -d '\r' | awk -v n="$name" '$NF == n { print $5 }')
if [ "$got" != "$want" ]; then
    echo "NOT SENT: the Vita's $name is ${got:-missing} bytes, the build's $want. Run it again."
    exit 1
fi

date +%Y-%m-%d-%H%M%S > "$out/.sent"  # make log: screenshots from now on are this project's

mkdir -p "$out/vita_backup"
old="$out/vita_backup/config_$(date +%Y-%m-%d_%H%M%S).txt"
curl $lim --fail -sS -o "$old" "$tai/config.txt" && [ -s "$old" ] || {
    rm -f "$old"
    echo "Couldn't read ur0:tai/config.txt: nothing changed in it. Run it again."
    exit 1
}
if tr -d '\r' < "$old" | grep -qixF "$line"; then
    rm -f "$old"
    echo "config.txt already has $line"
    exit 0
fi
# After *main's last plugin line in a row, with the file's own line endings.
new="$out/config_new.txt"
awk -v line="$line" '
    { l[NR] = $0; t = $0; sub(/\r$/, "", t); if (!m && tolower(t) == "*main") m = NR; p[NR] = t ~ /^u[rx]0:/ }
    END {
        if (!m) exit 1
        at = m; while (at < NR && p[at + 1]) at++
        cr = l[m] ~ /\r$/ ? "\r" : ""
        for (i = 1; i <= NR; i++) { print l[i]; if (i == at) print line cr }
    }' "$old" > "$new" || {
    echo "config.txt has no *main: nothing changed in it. Add $line under *main in VitaShell."
    exit 1
}
if [ "$(diff "$old" "$new" | grep -c '^>')" != 1 ] || diff "$old" "$new" | grep '^<' > /dev/null; then
    echo "config.txt would change by more than one line: left as it is. Add $line under *main in VitaShell."
    exit 1
fi
curl $lim --fail -sS -T "$new" "$tai/config.txt"
curl $lim --fail -sS -o "$out/config_check.txt" "$tai/config.txt"
if ! cmp -s "$new" "$out/config_check.txt"; then
    curl $lim --fail -sS -T "$old" "$tai/config.txt" && echo "config.txt didn't arrive whole: your own put back. Run it again." ||
        echo "config.txt didn't arrive whole, and the Vita stopped answering. DON'T restart it: run make send again. Your own is in $old"
    exit 1
fi
rm -f "$new" "$out/config_check.txt"
echo "config.txt: $line added under *main (yours before it: $old)"
