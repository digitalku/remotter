#!/bin/sh
# Copies the tree the Flatpak builds from to scratch/flatpak/src.
#   source.sh commit     what HEAD holds (build-release.sh)
#   source.sh worktree   the working tree, uncommitted edits included
#                        (build-local.sh)
# No build/, scratch/ or logo kit reaches the build either way.
set -eu

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
src="$root/scratch/flatpak/src"
cd "$root"

rm -rf "$src"
mkdir -p "$src"
case "${1:-}" in
  commit) git archive --format=tar HEAD | tar -xf - -C "$src" ;;
  worktree)
    git ls-files -z --cached --others --exclude-standard |
      tar --null --files-from=- --ignore-failed-read -cf - | tar -xf - -C "$src" ;;
  *) echo "usage: source.sh commit|worktree" >&2; exit 2 ;;
esac

# The commit, for About and --version (there is no .git in the copy)
rev=$(git rev-parse --short HEAD)
if [ "${1}" = worktree ] && [ -n "$(git status --porcelain --untracked-files=no)" ]; then
  rev="$rev-modified"
fi
echo "$rev" > "$src/.remotter-git-revision"

# Not part of the program: upstream Remmina's own packaging, CI, and the
# logo kit the icons are made from (scripts/remotter-make-icons.py).
rm -rf "$src/flatpak" "$src/snap" "$src/ci" "$src/remotter-logo-kit" "$src/packaging"
echo "source.sh: $(find "$src" -type f | wc -l) files in $src"
