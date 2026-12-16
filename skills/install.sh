#!/usr/bin/env bash
# install.sh — link the Argand skills where an agent looks for skills.
#
#   skills/install.sh --project DIR      into DIR/.claude/skills, DIR/.agents/skills and DIR/.gemini/skills
#   skills/install.sh --user             into the same three directories under your home directory
#   skills/install.sh --project DIR --copy          copy instead of linking
#   skills/install.sh --project DIR --only claude   one of: claude, agents, gemini
#   skills/install.sh --project DIR --remove        take away what this script put there
#
# A link follows this checkout, so a skill that changes here changes there.
# Anything already in a target that is not a link made by this script is left
# alone and named. The skills had names beginning with nocturne before: what
# this script put there under those names is taken away.
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd -P)"
target="" mode=link only="" remove=0
while [ $# -gt 0 ]; do
  case "$1" in
    --project) [ $# -ge 2 ] || { echo "install: --project needs a directory" >&2; exit 2; }; target="$2"; shift 2 ;;
    --user) target="$HOME"; shift ;;
    --copy) mode=copy; shift ;;
    --only) [ $# -ge 2 ] || { echo "install: --only needs claude, agents or gemini" >&2; exit 2; }; only="$2"; shift 2 ;;
    --remove) remove=1; shift ;;
    -h|--help) sed -n '2,13p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
    *) echo "install: unknown argument $1" >&2; exit 2 ;;
  esac
done
[ -n "$target" ] || { echo "install: say where: --project DIR or --user" >&2; exit 2; }
[ -d "$target" ] || { echo "install: $target is not a directory" >&2; exit 1; }
case "$only" in ""|claude|agents|gemini) ;; *) echo "install: --only takes claude, agents or gemini" >&2; exit 2 ;; esac

status=0
for kind in claude agents gemini; do
  [ -z "$only" ] || [ "$only" = "$kind" ] || continue
  dest="$target/.$kind/skills"
  [ "$remove" = 1 ] || mkdir -p "$dest"
  for place in "$dest"/nocturne*; do
    name="$(basename "$place")"
    if [ -L "$place" ]; then
      # A link of this script's whose skill has its new name now, so that it leads nowhere.
      case "$(readlink "$place")" in */skills/"$name"|*/skills/"$name"/) [ -e "$place" ] || { rm "$place"; echo "took away $place (its name is argand${name#nocturne} now)"; } ;; esac
    elif [ -f "$place/.nocturne-skill" ]; then rm -rf "$place"; echo "took away $place (its name is argand${name#nocturne} now)"; fi
  done
  for skill in "$here"/*/; do
    [ -f "$skill/SKILL.md" ] || continue
    name="$(basename "$skill")"
    place="$dest/$name"
    if [ -L "$place" ]; then
      # Ours if it points into a skills directory holding this skill.
      case "$(readlink "$place")" in */skills/"$name"|*/skills/"$name"/) rm "$place" ;; *) echo "install: left $place (a link to somewhere else)"; status=1; continue ;; esac
    elif [ -e "$place" ]; then
      if [ "$mode" = copy ] && [ -f "$place/.argand-skill" ]; then rm -rf "$place"
      elif [ "$remove" = 1 ] && [ -f "$place/.argand-skill" ]; then rm -rf "$place"; continue
      else echo "install: left $place (already there, not made by this script)"; status=1; continue; fi
    fi
    [ "$remove" = 1 ] && continue
    if [ "$mode" = copy ]; then cp -R "${skill%/}" "$place" && : > "$place/.argand-skill"
    else ln -s "${skill%/}" "$place"; fi
  done
  [ "$remove" = 1 ] && echo "removed from $dest" || echo "$mode: $dest"
done
exit $status
