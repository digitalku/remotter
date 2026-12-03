#!/bin/sh
# Builds the Flatpak of a release into scratch/flatpak/repo, for publishing on
# the Digitalku remote (flatpak.digitalku.com). It installs nothing, and it
# refuses to build anything but a tagged release: a clean working tree whose
# HEAD is the tag v<version>, where <version> is REMOTTER_VERSION in
# CMakeLists.txt.
#
# Publishing is the next step, from the digitalku-flatpak repository; its
# RELEASING.md has the whole sequence.
set -eu

root=$(git -C "$(dirname "$0")" rev-parse --show-toplevel)
out="$root/scratch/flatpak"
metainfo=data/desktop/com.digitalku.remotter.appdata.xml
cd "$root"

die() { printf 'build-release.sh: %s\n' "$*" >&2; exit 1; }

version=$(sed -n 's/^set(REMOTTER_VERSION "\(.*\)")$/\1/p' CMakeLists.txt | head -n 1)
[ -n "$version" ] || die "no REMOTTER_VERSION in CMakeLists.txt"
tag="v$version"

[ -z "$(git status --porcelain --untracked-files=no)" ] ||
  die "the working tree has changes; a release is built from a commit"
git rev-parse -q --verify "refs/tags/$tag" >/dev/null ||
  die "there is no tag $tag for the version in CMakeLists.txt"
[ "$(git rev-parse HEAD)" = "$(git rev-parse "$tag^{commit}")" ] ||
  die "HEAD is not $tag; check the tag out, or tag this commit"
grep -q "<release version=\"$version\"" "$metainfo" ||
  die "the metainfo has no <release version=\"$version\">"

packaging/flatpak/source.sh commit

flatpak run --no-documents-portal org.flatpak.Builder --user --force-clean --disable-rofiles-fuse \
  --state-dir="$out/state" --repo="$out/repo" \
  --subject="Remotter $version ($tag)" \
  "$out/build" "$root/packaging/flatpak/com.digitalku.remotter.yml"

commit=$(flatpak run --no-documents-portal --command=ostree org.flatpak.Builder rev-parse \
  --repo="$out/repo" "app/com.digitalku.remotter/$(flatpak --default-arch)/master")
printf '\nBuilt Remotter %s as %s in %s\n' "$version" "$commit" "$out/repo"
printf 'Next, in digitalku-flatpak:\n  scripts/publish.sh --subject "Remotter %s" com.digitalku.remotter %s\n' \
  "$version" "$out/repo"
