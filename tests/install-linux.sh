#!/bin/sh
# Usage: sh tests/install-linux.sh /absolute/path/to/unpacked/gushchizm
set -eu
unset CDPATH
dot=
[ "$#" -eq 1 ] && [ "${1##*/}" = gushchizm ] && [ "${1#/}" != "$1" ] || exit 2
source_dir=${1%/*}
root=$(mktemp -d "${TMPDIR:-/tmp}/gushchizm.XXXXXX")
trap 'rm -rf "$root"' EXIT
package="$root/Player files"
installer=$package/install-linux.sh
mkdir "$package"
cp "$1" "$source_dir/install-linux.sh" "$package/"
if [ -d "$source_dir/lib" ]; then
    cp -R "$source_dir/lib" "$source_dir/licenses" "$package/"
fi
cd "$root"

# Use only the temporary startup files, even if /etc/profile resets HOME.
run_clean() {
    env -i HOME="$home" SHELL="$shell" ZDOTDIR="${dot:-$home}" PATH=/usr/bin:/bin TERM=xterm "$@"
}
install_player() { run_clean sh "$installer"; }
expect_failure() {
    if install_player; then echo 'Expected installer to refuse an unsafe update.' >&2; exit 1; fi
}
check_shell() {
    run_clean "$shell" -ec '
        for file in "$@"; do . "$file"; done
        test "$(command -v gushchizm)" = "$HOME/.local/bin/gushchizm"
        case "$PATH" in *"$HOME/.local/bin":*"$HOME/.local/bin"*) exit 1 ;; esac
        gushchizm --version
    ' test "$@"
}

home="$root/Пользователь A"
shell=/bin/sh
target=$home/.local/bin/gushchizm
app=$home/.local/lib/gushchizm
mkdir "$home"
printf '%s' '# No final newline' > "$home/.profile"
install_player
grep -qx '# No final newline' "$home/.profile"
check_shell "$home/.profile" "$home/.profile"
cmp "$package/gushchizm" "$target"
cp "$home/.profile" original.profile
if [ -d "$package/lib" ]; then
    test "$(readlink "$target")" = "$app/gushchizm"
    diff -r "$package/lib" "$app/lib"
    diff -r "$package/licenses" "$app/licenses"
    ln "$app/gushchizm" original.player
else
    test ! -L "$target"
    ln "$target" original.player
fi
install_player
test "$target" -ef original.player
cmp original.profile "$home/.profile"

# Switching between a release and a local build leaves unrelated files intact.
if [ -d "$package/lib" ]; then
    chmod -x "$package/gushchizm"
    expect_failure
    test "$target" -ef original.player
    chmod +x "$package/gushchizm"
    printf 'keep\n' > "$app/lib/extra.txt"
    mv "$package/lib" saved-lib
    install_player
    test ! -L "$target"
    cmp "$package/gushchizm" "$target"
    mv saved-lib "$package/lib"
    install_player
    test "$(readlink "$target")" = "$app/gushchizm"
    grep -qx keep "$app/lib/extra.txt"
    check_shell "$home/.profile"
    set -- "$app"/lib/libavcodec.so.*
    rm "$1"
    ln -s "$root/original.player" "$1"
    expect_failure
    test -L "$1"
fi

rm "$target"
printf 'unrelated program\n' > "$target"
expect_failure
grep -qx 'unrelated program' "$target"
rm "$target"
ln -s "$root/original.player" "$target"
expect_failure
test -L "$target"

if command -v bash >/dev/null; then
    home="$root/Bash"
    shell=$(command -v bash)
    mkdir "$home"
    printf 'export PATH="$HOME/.local/bin:$PATH"\n' > "$home/.profile"
    cp "$home/.profile" configured.profile
    install_player
    test ! -e "$home/.bash_profile"
    cmp configured.profile "$home/.profile"
    check_shell "$home/.profile" "$home/.bashrc"
    check_shell "$home/.bashrc"
    touch "$home/.bash_login"
    install_player
    check_shell "$home/.bash_login"
    rm "$home/.bashrc"
    ln -s "$root/configured.profile" "$home/.bashrc"
    printf 'untouched\n' > configured.profile
    expect_failure
    grep -qx untouched configured.profile
fi
if command -v zsh >/dev/null; then
    home="$root/Zsh"
    shell=$(command -v zsh)
    dot="$home/Custom startup"
    mkdir -p "$dot"
    install_player
    check_shell "$dot/.zprofile" "$dot/.zshrc"
    check_shell "$dot/.zshrc"
fi
home="$root/Other"
shell=/usr/bin/fish
mkdir "$home"
install_player > hint
grep -q 'PATH' hint
test ! -e "$home/.profile"
run_clean "$home/.local/bin/gushchizm" --version
printf 'Linux user install and shell startup checks passed.\n'
