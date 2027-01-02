#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 dirkjink
#
# SPDX-License-Identifier: BSD-3-Clause
#
# Applies the repository settings this project relies on, through the
# GitHub API (gh, logged in with admin rights on the repository). Safe to
# run again: every step sets the state, none adds to it.
#
#   - merging: auto-merge allowed, head branches deleted after the merge;
#   - description and homepage: from vcpkg.json and the Pages URL;
#   - Actions: the default token reads only, and cannot approve PRs;
#   - private vulnerability reporting (SECURITY.md sends reports there);
#   - Dependabot alerts and security updates: a pull request as soon as an
#     advisory affects a pinned action or Python tool, not only weekly;
#   - "master": branch protection and the ruleset "protect-master", with the
#     checks "Build", "Build site" and "Build site (MkDocs)" required from
#     GitHub Actions (app 15368), no force push, no deletion, review
#     conversations resolved, and no bypass, for administrators either: a
#     change reaches master only through a pull request whose checks passed.
#     Not strict: a branch need not be up to date with master before the
#     merge, because a nightly run checks master again after a change. Scorecard
#     reads the ruleset, which the default token can see
#     (.github/workflows/scorecard.yml);
#   - GitHub Pages from the Docs workflow, deployable from "master" only.
#
# Stops before the first change if the default branch is not "master": the
# workflows, the settings below and the links name that branch.
#
# Usage: .github/scripts/configure-repository.sh [<owner>/<repo>]
#        (default: the repository of the current checkout)

set -euo pipefail

repo="${1:-$(gh repo view --json nameWithOwner --jq .nameWithOwner)}"
owner="${repo%%/*}"
name="${repo#*/}"
api() { gh api -H "Accept: application/vnd.github+json" "$@"; }

default_branch=$(api "repos/$repo" --jq .default_branch)
if [ "$default_branch" != master ]; then
  {
    echo "error: the default branch of $repo is '$default_branch', not 'master';" \
      "nothing was changed."
    echo "The workflows and these settings name 'master'. Rename the branch, then run this again:"
    echo "  gh api -X POST 'repos/$repo/branches/$default_branch/rename' -f new_name=master"
  } >&2
  exit 1
fi
echo "configuring $repo"

description=$(jq -r '.description // empty' vcpkg.json)
pages_url="https://${owner,,}.github.io/${name}/"
api -X PATCH "repos/$repo" \
  -F allow_auto_merge=true -F delete_branch_on_merge=true \
  -f description="$description" -f homepage="$pages_url" >/dev/null
echo "  merging, description, homepage: done"

api -X PUT "repos/$repo/actions/permissions/workflow" \
  -f default_workflow_permissions=read -F can_approve_pull_request_reviews=false
echo "  Actions token: read-only"

api -X PUT "repos/$repo/private-vulnerability-reporting" >/dev/null
echo "  private vulnerability reporting: enabled"

api -X PUT "repos/$repo/vulnerability-alerts" >/dev/null
api -X PUT "repos/$repo/automated-security-fixes" >/dev/null
echo "  Dependabot alerts and security updates: enabled"

api -X PUT "repos/$repo/branches/master/protection" --input - >/dev/null <<'JSON'
{
  "required_status_checks": {
    "strict": false,
    "checks": [
      { "context": "Build", "app_id": 15368 },
      { "context": "Build site", "app_id": 15368 },
      { "context": "Build site (MkDocs)", "app_id": 15368 }
    ]
  },
  "enforce_admins": true,
  "required_pull_request_reviews": null,
  "restrictions": null,
  "allow_force_pushes": false,
  "allow_deletions": false,
  "required_conversation_resolution": true
}
JSON
echo "  branch protection of master: done"

ruleset='{
  "name": "protect-master",
  "target": "branch",
  "enforcement": "active",
  "bypass_actors": [],
  "conditions": { "ref_name": { "include": ["~DEFAULT_BRANCH"], "exclude": [] } },
  "rules": [
    { "type": "deletion" },
    { "type": "non_fast_forward" },
    { "type": "required_status_checks",
      "parameters": {
        "strict_required_status_checks_policy": false,
        "do_not_enforce_on_create": false,
        "required_status_checks": [
          { "context": "Build", "integration_id": 15368 },
          { "context": "Build site", "integration_id": 15368 },
          { "context": "Build site (MkDocs)", "integration_id": 15368 }] } },
    { "type": "pull_request",
      "parameters": {
        "required_approving_review_count": 0,
        "dismiss_stale_reviews_on_push": false,
        "require_code_owner_review": false,
        "require_last_push_approval": false,
        "required_review_thread_resolution": true,
        "allowed_merge_methods": ["merge", "squash", "rebase"] } }
  ]
}'
ruleset_id=$(api "repos/$repo/rulesets" --jq '.[] | select(.name == "protect-master") | .id')
if [ -n "$ruleset_id" ]; then
  api -X PUT "repos/$repo/rulesets/$ruleset_id" --input - <<<"$ruleset" >/dev/null
else
  api -X POST "repos/$repo/rulesets" --input - <<<"$ruleset" >/dev/null
fi
echo "  ruleset protect-master: done"

if api "repos/$repo/pages" >/dev/null 2>&1; then
  api -X PUT "repos/$repo/pages" -f build_type=workflow
else
  api -X POST "repos/$repo/pages" -f build_type=workflow >/dev/null
fi
api -X PUT "repos/$repo/environments/github-pages" --input - >/dev/null <<'JSON'
{ "deployment_branch_policy": { "protected_branches": false, "custom_branch_policies": true } }
JSON
# Read first, then compare: grep -q in the pipe would end it early, and
# pipefail would take the broken pipe for a failed read.
policies=$(api "repos/$repo/environments/github-pages/deployment-branch-policies" \
  --jq '.branch_policies[].name')
if ! grep -qx master <<<"$policies"; then
  api -X POST "repos/$repo/environments/github-pages/deployment-branch-policies" \
    -f name=master -f type=branch >/dev/null
fi
echo "  GitHub Pages from the Docs workflow, deployed from master only: done ($pages_url)"
