#!/bin/sh
# The release ships this file as Install.command beside the player.
set -eu
PATH=/usr/bin:/bin:/usr/sbin:/sbin
unset CDPATH
fail() { printf '%s\n' "$*" >&2; exit 1; }

case ${HOME-} in
    *:*) fail 'A colon in HOME cannot be represented in PATH.' ;;
    /*) ;;
    *) fail 'Set HOME to an absolute path before installing.' ;;
esac
source_file=$(cd "$(dirname "$0")" && pwd)/gushchizm
bin=$HOME/.local/bin
target=$bin/gushchizm

# Recognize previous releases without executing an unknown file from PATH.
is_player() {
    [ -f "$1" ] && LC_ALL=C grep -aFq 'Usage: gushchizm [options] [file or directory ...]' "$1"
}
is_player "$source_file" || fail 'Missing player. Extract the full archive or run ./build-macos.sh first.'
if [ -L "$target" ] || { [ -e "$target" ] && ! is_player "$target"; }; then
    fail "Refusing to overwrite an unrelated file or link at $target"
fi

# Login and interactive shells can start with different inherited paths.
case ${SHELL:-/bin/zsh} in
    */zsh|zsh)
        dot=${ZDOTDIR:-$HOME}
        set -- "$dot/.zprofile" "$dot/.zshrc" ;;
    */bash|bash)
        login=$HOME/.bash_profile
        for file in "$login" "$HOME/.bash_login" "$HOME/.profile"; do
            if [ -e "$file" ]; then login=$file; break; fi
        done
        set -- "$login" "$HOME/.bashrc" ;;
    *) fail 'Automatic PATH setup supports zsh and bash. Copy gushchizm to a directory on your PATH.' ;;
esac

path_line='case ":${PATH-}:" in *":$HOME/.local/bin:"*) ;; *) export PATH="${PATH:+$PATH:}$HOME/.local/bin" ;; esac # gushchizm'
has_path() {
    [ -f "$1" ] && grep -Fqx -e "$path_line" -e 'export PATH="$HOME/.local/bin:$PATH"' \
        -e "export PATH=\"$bin:\$PATH\"" "$1"
}
for file do
    has_path "$file" && continue
    if [ -L "$file" ] || { [ -e "$file" ] && { [ ! -f "$file" ] || [ ! -w "$file" ]; }; }; then
        fail "Cannot safely edit $file. Add the following line there and retry:
$path_line"
    fi
done

mkdir -p "$bin"
if [ ! -x "$target" ] || ! cmp -s "$source_file" "$target"; then
    tmp=$(mktemp "$bin/.gushchizm.XXXXXX")
    trap 'rm -f "$tmp"' EXIT
    cp "$source_file" "$tmp"
    chmod 755 "$tmp"
    mv -f "$tmp" "$target"
fi

for file do
    has_path "$file" && continue
    printf '\n%s\n' "$path_line" >> "$file"
    printf 'Updated %s\n' "$file"
done
printf 'Installed %s\nOpen a new terminal and run gushchizm.\n' "$target"
