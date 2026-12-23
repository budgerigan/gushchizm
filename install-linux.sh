#!/bin/sh
# Install either a source build or an extracted Linux release.
set -eu
PATH=/usr/bin:/bin:/usr/sbin:/sbin
unset CDPATH
fail() { printf '%s\n' "$*" >&2; exit 1; }

case ${HOME-} in
    *:*) fail 'A colon in HOME cannot be represented in PATH.' ;;
    /*) ;;
    *) fail 'Set HOME to an absolute path before installing.' ;;
esac
package=$(cd "$(dirname "$0")" && pwd)
bin=$HOME/.local/bin
target=$bin/gushchizm
app=$HOME/.local/lib/gushchizm

# Identify old versions without executing anything from the user's PATH.
is_player() {
    [ -f "$1" ] && LC_ALL=C grep -aFq 'Usage: gushchizm [options] [file or directory ...]' "$1"
}
is_player "$package/gushchizm" || fail 'Missing player. Extract the full archive or run ./build-linux.sh first.'
if [ -L "$target" ]; then
    [ "$(readlink "$target")" = "$app/gushchizm" ] && [ ! -d "$target" ] ||
        fail "Refusing to overwrite an unrelated link at $target"
elif [ -e "$target" ] && ! is_player "$target"; then
    fail "Refusing to overwrite an unrelated file at $target"
fi

# A release needs its private FFmpeg libraries relative to the real executable.
bundled=no
if [ -d "$package/lib" ]; then
    bundled=yes
    for name in libavformat libavcodec libavutil libswresample; do
        set -- "$package/lib/$name.so."*
        [ -f "$1" ] || fail "Missing $name. Extract the full release archive."
    done
    if [ -L "$app" ] || [ -L "$app/gushchizm" ] || { [ -e "$app" ] && ! is_player "$app/gushchizm"; }; then
        fail "Cannot safely update $app"
    fi
    for dir in lib licenses; do
        [ ! -L "$app/$dir" ] || fail "Cannot safely update $app/$dir"
        for file in "$package/$dir/"*; do
            [ -f "$file" ] && [ ! -L "$file" ] || fail "Missing or invalid package file: $file"
            dest=$app/$dir/${file##*/}
            if [ -L "$dest" ] || { [ -e "$dest" ] && [ ! -f "$dest" ]; }; then
                fail "Cannot safely update $dest"
            fi
        done
    done
    "$package/gushchizm" --version >/dev/null || fail 'This release cannot run on this system. Check the CPU and libc requirements.'
fi

case ${SHELL:-/bin/sh} in
    */zsh|zsh)
        dot=${ZDOTDIR:-$HOME}
        case $dot in /*) ;; *) fail 'Set ZDOTDIR to an absolute path.' ;; esac
        set -- "$dot/.zprofile" "$dot/.zshrc" ;;
    */bash|bash)
        # Bash reads only the first matching login file. Do not mask .profile.
        for login in "$HOME/.bash_profile" "$HOME/.bash_login" "$HOME/.profile"; do
            if [ -e "$login" ] || [ -L "$login" ]; then break; fi
        done
        set -- "$login" "$HOME/.bashrc" ;;
    */sh|sh|*/dash|dash) set -- "$HOME/.profile" ;;
    *) set -- ;;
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

# Stage replacements so a running player keeps its original files.
mkdir -p "$bin"
stage=$(mktemp -d "$bin/.gushchizm.XXXXXX")
trap 'rm -f "$stage/file"; rmdir "$stage"' EXIT
copy_file() {
    if [ ! -L "$2" ] && cmp -s "$1" "$2" && { [ "$3" = 644 ] || [ -x "$2" ]; }; then
        return
    fi
    cp "$1" "$stage/file"
    chmod "$3" "$stage/file"
    mv -f "$stage/file" "$2"
}
if [ "$bundled" = yes ]; then
    mkdir -p "$app/lib" "$app/licenses"
    for dir in lib licenses; do
        for file in "$package/$dir/"*; do
            copy_file "$file" "$app/$dir/${file##*/}" 644
        done
    done
    copy_file "$package/gushchizm" "$app/gushchizm" 755
    if [ ! -L "$target" ]; then
        ln -s "$app/gushchizm" "$stage/file"
        mv -f "$stage/file" "$target"
    fi
else
    # A local build uses system libraries. Leave any previous bundle untouched.
    copy_file "$package/gushchizm" "$target" 755
fi

for file do
    has_path "$file" && continue
    printf '\n%s\n' "$path_line" >> "$file"
    printf 'Updated %s\n' "$file"
done
printf 'Installed %s\n' "$target"
if [ "$#" -eq 0 ]; then
    printf 'Add %s to PATH in your shell, then run gushchizm.\n' "$bin"
else
    printf 'Open a new terminal and run gushchizm.\n'
fi
