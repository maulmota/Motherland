#!/bin/sh
# Run from any directory. Only "start" may advance the current branch.
set -u
mode=${1:-check}
case "$mode" in
    start|check) ;;
    *) echo "Usage: sync.sh [start|check]" >&2; exit 1 ;;
esac
[ "$#" -le 1 ] || { echo "Expected only start or check." >&2; exit 1; }
review() { echo "REVIEW - $*" >&2; exit 2; }
unknown() { echo "UNVERIFIED - $*" >&2; exit 3; }
cd "$(dirname "$0")/.." || unknown "Cannot enter the checkout."
export GIT_TERMINAL_PROMPT=0 GCM_INTERACTIVE=never GIT_OPTIONAL_LOCKS=0
command -v git >/dev/null || unknown "Git is unavailable."
prefix=$(git rev-parse --show-prefix 2>/dev/null) || unknown "Source archive or unavailable repository. No sync."
[ -z "$prefix" ] && [ -f CMakeLists.txt ] || unknown "Not at the Motherland repository root."

branch=$(git symbolic-ref -q HEAD) || review "Detached HEAD. Keep the selected revision intact."
short=${branch#refs/heads/}
original=$(git rev-parse --verify HEAD) || unknown "No starting commit."
printf 'Motherland | %s | %s | %s\n' "$(uname -s)" "$short" "$original"
idle() {
    for mark in MERGE_HEAD rebase-apply rebase-merge REVERT_HEAD CHERRY_PICK_HEAD sequencer BISECT_START index.lock; do
        path=$(git rev-parse --git-path "$mark") || unknown "Cannot inspect Git state."
        [ ! -e "$path" ] || review "Git operation in progress ($mark). Retry after it finishes."
    done
}
same_head() {
    [ "$(git symbolic-ref -q HEAD)" = "$branch" ] && [ "$(git rev-parse --verify HEAD)" = "$original" ] ||
        review "Local branch or HEAD changed during sync. Re-read the checkout."
}
status() {
    git status --porcelain=v1 --untracked-files=normal --ignore-submodules=none
}
idle
initial=$(status) || unknown "Cannot inspect local changes."
remotes=$(git remote) || unknown "Cannot list remotes."
[ -n "$remotes" ] || unknown "No remote. Preserve this local snapshot and follow any studio instructions."
if printf '%s\n' "$remotes" | grep -qx upstream; then
    base=upstream
elif printf '%s\n' "$remotes" | grep -qx origin; then
    base=origin
else
    [ "$(printf '%s\n' "$remotes" | wc -l)" -eq 1 ] || review "Multiple remotes without upstream or origin."
    base=$remotes
fi
tracking=$(git for-each-ref --format='%(upstream)' "$branch") || unknown "Cannot read branch tracking."
peer=$(git config --get "branch.$short.remote" || :)
merge=$(git config --get "branch.$short.merge" || :)
[ -n "$peer" ] || peer=$base
[ "$peer" != . ] || review "Local upstream. Check the intended remote before integrating."
case "$base:$peer" in -*|*:-*) unknown "Unexpected remote name." ;; esac

# Fetch tracking refs only. Check the advertised default, including renamed defaults.
# A failed fetch, deleted branch or restricted refspec must not look current.
fetch() {
    git -c fetch.prune=false -c "remote.$1.prune=false" fetch --quiet --no-tags --no-recurse-submodules "$1" ||
        unknown "Cannot fetch $1. Check connectivity and authentication."
}
fetch "$base"
if [ "$peer" != "$base" ]; then fetch "$peer"; fi
advertised=$(git ls-remote --symref "$base" HEAD "$branch") || unknown "Cannot verify $base."
default=$(printf '%s\n' "$advertised" | awk '$1=="ref:" && $3=="HEAD" {print $2}')
case "$default" in refs/heads/*) ;; *) unknown "Remote default branch is unknown." ;; esac
default_ref="refs/remotes/$base/${default#refs/heads/}"
tip=$(printf '%s\n' "$advertised" | awk '$2=="HEAD" {print $1}')
[ -n "$tip" ] && [ "$(git rev-parse --verify "$default_ref" 2>/dev/null)" = "$tip" ] ||
    unknown "Default branch moved or is outside the fetch refspec. Fetch and check again."
printf 'Base %s %s\n' "${default_ref#refs/remotes/}" "$tip"

if [ "$peer" != "$base" ]; then
    advertised=$(git ls-remote "$peer" "$branch") || unknown "Cannot verify $peer."
fi
remote_tip=$(printf '%s\n' "$advertised" | awk -v ref="$branch" '$1!="ref:" && $2==ref {print $1}')
# A topic cut from origin/main may inherit that tracking ref. Compare
# against the base without rewriting config or treating it as the topic tip.
if [ "$branch" != "$default" ] && [ "$peer" = "$base" ] &&
   [ "$merge" = "$default" ] && [ "$tracking" = "$default_ref" ]; then
    [ -z "$remote_tip" ] || review "Another branch has this topic name. Verify ownership and tracking."
    echo "Topic tracks the default branch as a base only."
elif [ -n "$tracking" ] || [ -n "$merge" ]; then
    [ "$merge" = "$branch" ] && [ "$tracking" = "refs/remotes/$peer/$short" ] ||
        review "Branch tracks a different name. Inspect its upstream manually."
    [ -n "$remote_tip" ] && [ "$(git rev-parse --verify "$tracking" 2>/dev/null)" = "$remote_tip" ] ||
        unknown "Upstream disappeared, moved or is outside the fetch refspec."
    printf 'Tracking %s/%s %s\n' "$peer" "$short" "$remote_tip"
elif [ -n "$remote_tip" ]; then
    review "A remote branch already uses this name. Check ownership before tracking it."
fi

idle
same_head
if [ -n "$remote_tip" ] && ! git merge-base --is-ancestor "$remote_tip" "$original"; then
    git merge-base --is-ancestor "$original" "$remote_tip" ||
        review "Histories diverged or are shallow. Inspect both sides before integration."
    [ "$mode" = start ] || review "Upstream advanced. Inspect the incoming changes and rerun start when safe."
    [ -z "$initial" ] || review "Local edits present. Incoming commits left unapplied."
    now=$(status) || unknown "Cannot recheck edits."
    [ -z "$now" ] || review "Worktree changed during fetch."
    same_head
    git -c merge.autoStash=false -c submodule.recurse=false merge --ff-only --no-overwrite-ignore --no-edit "$remote_tip" ||
        review "Fast-forward refused. Inspect local files."
    original=$remote_tip
    same_head
    echo "Updated to $original. Re-read changed instructions and source."
fi
git merge-base --is-ancestor "$tip" "$original" ||
    review "Default branch has new work. Compare with $default_ref and integrate on your topic."
idle
same_head
final=$(status) || unknown "Cannot recheck the worktree."
if [ -n "$final" ]; then echo "Local edits preserved. Inspect git status before editing."; fi
if [ -z "$remote_tip" ]; then
    echo "CURRENT - includes the fetched base. This branch is local only."
elif [ "$original" != "$remote_tip" ]; then
    echo "CURRENT - includes both fetched tips. Local commits are ahead."
else
    echo "CURRENT - includes both fetched tips."
fi
