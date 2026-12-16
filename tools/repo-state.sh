#!/usr/bin/env bash
# Inventory the shared repository from either its bare directory or a checkout.
set -eu
git rev-parse --git-dir >/dev/null
branches=$(git for-each-ref --format='%(refname:strip=2)' refs/heads)
printf 'Local branches\n%s\n' "$branches"
active=0
while IFS= read -r branch; do
    case "$branch" in main|archive/*|'') ;; *) active=$((active + 1));; esac
done <<< "$branches"
failed=0
if (( active > 1 )); then
    printf 'Found %d work branches (maximum 1).\n' "$active"
    failed=1
fi
printf '\nBranches outside main\n'
git for-each-ref --no-merged=refs/heads/main --format='%(refname:strip=2)' refs/heads
printf '\nWorktrees\n'
worktree=
bare=0
while IFS= read -r -d '' field; do
    case "$field" in
        'worktree '*) worktree=${field#worktree };;
        bare) bare=1;;
        '')
            if (( bare )); then
                printf '%s (bare)\n' "$worktree"
            else
                printf '%s\n' "$worktree"
                status=$(git --no-optional-locks -C "$worktree" status --short --untracked-files=all) || exit 1
                if [[ -n "$status" ]]; then
                    printf '%s\n' "$status"
                    failed=1
                fi
            fi
            bare=0;;
    esac
done < <(git worktree list --porcelain -z)
exit "$failed"
