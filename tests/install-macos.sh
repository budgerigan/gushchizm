#!/bin/sh
# Usage from the repository root: sh tests/install-macos.sh /absolute/path/to/gushchizm
set -eu
player=${1:?Pass the path to the built player}
root=$(mktemp -d "${TMPDIR:-/tmp}/gushchizm.XXXXXX")
trap 'rm -rf "$root"' EXIT
package="$root/Player files"
installer="$package/Install.command"
mkdir "$package"
cp install-macos.sh "$installer"
chmod +x "$installer"
cp "$player" "$package/gushchizm"
cd "$root"

# No user startup files or inherited PATH entries should influence these tests.
run_clean() {
    env -i HOME="$HOME" SHELL="$SHELL" PATH=/usr/bin:/bin:/usr/sbin:/sbin TERM=xterm "$@"
}
check_shell() {
    run_clean "$SHELL" "$1" '
        test "$(command -v gushchizm)" = "$HOME/.local/bin/gushchizm" || exit 1
        case "$PATH" in *"$HOME/.local/bin":*"$HOME/.local/bin"*) exit 1 ;; esac
        gushchizm --version
    '
}

HOME="$root/Пользователь A"
SHELL=/bin/zsh
target=$HOME/.local/bin/gushchizm
mkdir "$HOME"
printf '%s' '# Pre-existing settings without final newline' > "$HOME/.zshrc"
run_clean "$installer"
cmp "$package/gushchizm" "$target"
grep -qx '# Pre-existing settings without final newline' "$HOME/.zshrc"
cp "$HOME/.zshrc" original.zshrc
cp "$HOME/.zprofile" original.zprofile
ln "$target" original.player
run_clean "$installer"
test "$target" -ef original.player
cmp original.zshrc "$HOME/.zshrc"
cmp original.zprofile "$HOME/.zprofile"
check_shell -lic
check_shell -lc
check_shell -ic

# Preserve an existing explicit PATH entry. Refuse collisions and symlinks.
printf 'export PATH="%s/.local/bin:$PATH"\n' "$HOME" > "$HOME/.zprofile"
cp "$HOME/.zprofile" configured.zprofile
run_clean "$installer"
cmp configured.zprofile "$HOME/.zprofile"
rm "$target"
printf 'unrelated program\n' > "$target"
if run_clean "$installer"; then exit 1; fi
grep -qx 'unrelated program' "$target"
rm "$target"
ln -s "$root/original.player" "$target"
if run_clean "$installer"; then exit 1; fi
test -L "$target"

HOME="$root/Bash"
SHELL=/bin/bash
mkdir "$HOME"
printf '# Keep sourcing this profile\n' > "$HOME/.profile"
run_clean "$installer"
test ! -e "$HOME/.bash_profile"
check_shell -lc
check_shell -ic
printf 'macOS user install and shell startup checks passed.\n'
