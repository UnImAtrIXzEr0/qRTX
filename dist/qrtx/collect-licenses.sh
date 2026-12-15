#!/bin/bash
# Collects the license texts of the third-party libraries bundled with a qRTX package, from the
# packages of the build system they were taken from (nothing is written by hand), and writes
# THIRD-PARTY.md with package, version, bundled files and a link to the sources.
#
# Usage: collect-licenses.sh deb|msys2 <output dir> <bundled file>...
#   deb    Debian/Ubuntu build host (AppImage): owner via dpkg, licenses from
#          /usr/share/doc/<package>/copyright plus the texts in /usr/share/common-licenses they
#          refer to.
#   msys2  MSYS2 build host (Windows zip): owner via pacman, licenses from the package's
#          share/licenses/ files.
# Files no package owns are listed as such (they are part of qRTX itself or added separately).
set -euo pipefail

mode=$1; out=$2; shift 2
mkdir -p "$out/licenses"
declare -A owner=() files=()
unowned=()

if [ "$mode" = msys2 ]; then
  # Index of every DLL the installed packages own: basename -> package
  declare -A dllpkg=()
  while read -r pkg path; do
    dllpkg["$(basename "${path,,}")"]=$pkg
  done < <(pacman -Ql | awk 'tolower($2) ~ /\.dll$/')
fi

for f in "$@"; do
  name=$(basename "$f")
  pkg=""
  case $mode in
    deb)
      pkg=$(dpkg -S "*/$name" 2>/dev/null | grep -v '^diversion' | head -n 1 | cut -d: -f1 || true) ;;
    msys2)
      pkg=${dllpkg["${name,,}"]:-} ;;
    *) echo "unknown mode $mode" >&2; exit 1 ;;
  esac
  if [ -z "$pkg" ]; then unowned+=("$name"); continue; fi
  owner[$pkg]=1
  files[$pkg]="${files[$pkg]:-}${files[$pkg]:+, }$name"
done

md="$out/THIRD-PARTY.md"
{
  echo "# Third-party components"
  echo
  echo "qRTX itself is free software under the GNU General Public License, version 3 or later"
  echo "(see LICENSE and SOURCE.txt). The package also contains the following libraries,"
  echo "unchanged, as shipped by the build system's distribution ($mode). Their license texts are"
  echo "in the folder licenses/. They are shared libraries: they can be replaced by other"
  echo "versions without rebuilding qRTX."
  echo
  echo "| Package | Version | Bundled files | License files | Source |"
  echo "|---|---|---|---|---|"
} > "$md"

missing=0
for pkg in $(printf '%s\n' "${!owner[@]}" | sort); do
  dir="$out/licenses/$pkg"; mkdir -p "$dir"
  lic=()
  if [ "$mode" = deb ]; then
    read -r ver src < <(dpkg-query -W -f='${Version} ${source:Package}\n' "$pkg")
    if [ -e "/usr/share/doc/$pkg/copyright" ]; then
      cp -L "/usr/share/doc/$pkg/copyright" "$dir/copyright"; lic+=("licenses/$pkg/copyright")
      # Texts the copyright file only refers to
      for c in $(grep -o '/usr/share/common-licenses/[A-Za-z0-9.+_-]*' "$dir/copyright" | sort -u); do
        [ -f "$c" ] || continue
        mkdir -p "$out/licenses/common-licenses"
        cp -L "$c" "$out/licenses/common-licenses/"
      done
    fi
    srcurl="https://launchpad.net/ubuntu/+source/$src/$ver"
  else
    read -r _ ver < <(pacman -Q "$pkg")
    while read -r path; do
      cp -L "$path" "$dir/"; lic+=("licenses/$pkg/$(basename "$path")")
    done < <(pacman -Qlq "$pkg" | grep '/share/licenses/.*[^/]$' || true)
    # Not every MSYS2 package installs share/licenses: then its own copyright files elsewhere
    # (share/doc/...), then the license texts of the SPDX identifiers the package declares.
    if [ ${#lic[@]} -eq 0 ]; then
      while read -r path; do
        cp -L "$path" "$dir/"; lic+=("licenses/$pkg/$(basename "$path")")
      done < <(pacman -Qlq "$pkg" | grep -iE '/(copying|licen[cs]e|copyright|notice|authors)[^/]*$' | grep -v '/$' || true)
    fi
    if [ ${#lic[@]} -eq 0 ]; then
      ids=$(LC_ALL=C pacman -Qi "$pkg" | sed -n 's/^Licenses *: *//p' | sed 's/spdx://g; s/[()]/ /g' \
            | tr ' ' '\n' | grep -vE '^(AND|OR|WITH|)$' | grep -v ':' | sort -u || true)
      for id in $ids; do
        mkdir -p "$out/licenses/spdx"
        f="$out/licenses/spdx/$id.txt"
        if [ -f "$f" ] || curl -fsSL "https://raw.githubusercontent.com/spdx/license-list-data/main/text/$id.txt" -o "$f"; then
          lic+=("licenses/spdx/$id.txt")
        else
          rm -f "$f"
        fi
      done
      [ ${#lic[@]} -gt 0 ] && echo "$pkg: declared licenses $ids (SPDX texts)"
    fi
    srcurl="https://packages.msys2.org/packages/$pkg"
  fi
  if [ ${#lic[@]} -eq 0 ]; then
    missing=$((missing+1))
    echo "::warning::no license file found for $pkg"
    rmdir "$dir"
    declared=""
    [ "$mode" = msys2 ] && declared=$(LC_ALL=C pacman -Qi "$pkg" | sed -n 's/^Licenses *: *//p')
    licstr="no license file in the package${declared:+, declared license: $declared}; text in its source"
  else
    licstr=$(printf "%s " "${lic[@]}"); rmdir "$dir" 2>/dev/null || true
  fi
  echo "| $pkg | $ver | ${files[$pkg]} | $licstr | $srcurl |" >> "$md"
done

if [ -d "$out/licenses/spdx" ]; then
  { echo; echo "Where a package ships no license file, licenses/spdx/ holds the texts of the licenses it"
    echo "declares, from https://github.com/spdx/license-list-data; the copyright notices are in its source."; } >> "$md"
fi
if [ -d "$out/licenses/common-licenses" ]; then
  { echo; echo "Common license texts referred to by the files above: licenses/common-licenses/."; } >> "$md"
fi
if [ ${#unowned[@]} -gt 0 ]; then
  { echo; echo "Not from a distribution package (part of qRTX or listed below): ${unowned[*]}"; } >> "$md"
fi
echo "Collected licenses for ${#owner[@]} packages, $missing without license file."
