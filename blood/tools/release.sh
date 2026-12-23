#!/usr/bin/env bash
# Builds and publishes a release. There is one track: every installed launcher offers the newest
# release here as an update.
#
#   bash tools/release.sh                    the next version, published on GitHub
#   bash tools/release.sh --pack VERSION     only packs into dist/VERSION, for trying out
#
# Needs blood, python, vpk and gh, and bbhost.dll and its DLLs from host/build.sh in out/bin.
# Blood keeps deep folders in .blood, so run it from a short path (`subst B: <this repository>`).
set -euo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
repo=bentsignal/bloodborne-blood

[[ -f out/bin/bbhost.dll ]] || { echo "Build host first: bash host/build.sh" >&2; exit 1; }
publish=yes
if [[ "${1:-}" == --pack ]]; then
  publish=no
  version="${2:?which version?}"
else
  # The FSR submodule is patched in place by the port's own build, so it does not count.
  [[ -z "$(git status --porcelain --ignore-submodules=all)" ]] || { echo "Commit everything first." >&2; exit 1; }
  [[ "$(git branch --show-current)" == blood ]] || { echo "Releases come from the blood branch." >&2; exit 1; }
  git fetch --quiet --tags fork
  last="$(git tag --list 'blood-v0.1.*' --sort=-v:refname | head -n 1)"
  last="${last:-blood-v0.1.0}"
  version="0.1.$(( ${last##*.} + 1 ))"
fi
blood check
blood test launcher

work="dist/$version"
[[ ! -e "$work" ]] || { echo "$work is already there." >&2; exit 1; }
mkdir -p "$work/app/game" "$work/packed" "$work/release"

blood build launcher.main -o "$work/app/BloodborneBlood.exe" --release
python tools/finish.py "$work/app/BloodborneBlood.exe" "Bloodborne in Blood" "$version" --window
blood build loader.main -o "$work/app/game/bb-blood.exe" --release
python tools/finish.py "$work/app/game/bb-blood.exe" "Bloodborne, run by Blood" "$version"
cp -- out/bin/*.dll "$work/app/game/"

# Blood programs need Microsoft's C runtime, which a fresh Windows does not have.
runtime=("/c/Program Files (x86)/Microsoft Visual Studio/"*/*/VC/Redist/MSVC/*/x64/*CRT/vcruntime140.dll)
cp -- "${runtime[-1]}" "$work/app/"
cp -- "${runtime[-1]}" "$work/app/game/"
cp -- ../LICENSE "$work/app/LICENSE.txt"

vpk pack -u BloodborneBlood -v "$version" -p "$work/app" -e BloodborneBlood.exe \
  --packTitle "Bloodborne in Blood" --packAuthors bentsignal -i ../launcher/bloodborne.ico \
  -c win -r win-x64 -o "$work/packed" --delta None --noPortable --skipVeloAppCheck --shortcuts StartMenuRoot

out="$work/release"
cp -- "$work"/packed/*Setup.exe "$out/BloodborneBlood-Setup.exe"
cp -- "$work"/packed/*-full.nupkg "$work/packed/releases.win.json" "$out/"
ls -l "$out"

if [[ $publish == yes ]]; then
  git tag "blood-v$version"
  git push --quiet fork blood "blood-v$version"
  # The installed launchers read "latest", so the release appears only once every file is there.
  gh release create "blood-v$version" "$out"/* --repo "$repo" --draft --verify-tag \
    --title "Bloodborne in Blood $version" --notes-file tools/notes.md
  gh release edit "blood-v$version" --repo "$repo" --draft=false --latest
fi
