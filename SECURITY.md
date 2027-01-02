# Security policy

## Supported versions

Only the latest release receives security fixes, as a new release. They go
into `master` first. Older releases get none.

## Reporting a vulnerability

Please do **not** report vulnerabilities as public issues. Report them
privately through
[GitHub Security Advisories](https://github.com/dirkjink/stacktrail/security/advisories/new).

Helpful details:

- a description of the vulnerability and its impact
- the affected version or commit
- steps to reproduce, or a proof of concept if there is one

You will get an acknowledgment within a few days. Please allow reasonable
time for a fix before you disclose the vulnerability.

## Measures in place

- **The code is analyzed statically.** The CodeQL workflow
  (`.github/workflows/codeql.yml`) analyzes the C code and the workflow
  definitions on every change and weekly. Results are listed under
  Security → Code scanning.
- **Dependencies are checked continuously.** The Build workflow generates an
  SBOM (SPDX 2.3) of the workspace and its shipped vcpkg dependencies and
  fails when one of them is affected by an advisory known to
  [OSV](https://osv.dev/), on every pull request with code, in the night after a
  change of `master`, and weekly. The SBOM is attached
  to every run as an artifact (`docs/guide/vcpkg.md`, "The SBOM" and
  "Vulnerability scan"). Dependabot proposes updates of the vcpkg registry baseline, the
  SHA-pinned actions and the hash-pinned Python tools
  (`.github/dependabot.yml`), and opens a security update as soon as an
  advisory affects one of them.
- **Changes reach `master` only through checked pull requests.** The branch
  protection requires the checks "Build", "Build site" and "Build site
  (MkDocs)" and allows no bypass, for administrators either
  (`.github/scripts/configure-repository.sh`).
- **The build is reproducible.** The same commit with the same compiler gives
  byte-identical artifacts, wherever the source is checked out and with debug
  information. The Build workflow checks this on every change.
- **The repository setup is assessed publicly.** The OpenSSF Scorecard badge
  in the README links to the current result per check. It is an indicator,
  not a grade: some checks assume several maintainers and required reviews
  and score low for a single maintainer. Deductions accepted on purpose are
  explained where the decision is made, see the comment on `repo_token` in
  `.github/workflows/scorecard.yml`.
- **Release assets carry SLSA provenance.** The Release workflow builds the
  source archive and the SBOM from the release tag, attaches them to the
  GitHub release and adds an SLSA provenance signed via Sigstore
  (`*.intoto.jsonl`). The source archive is reproducible, so the provenance
  holds for every rebuilt copy. To verify a download, for example for version
  1.0.0:

  ```sh
  gh attestation verify stacktrail-1.0.0.tar.gz --repo dirkjink/stacktrail \
    --signer-workflow dirkjink/stacktrail/.github/workflows/release.yml \
    --source-ref refs/tags/v1.0.0
  ```

  To use the provenance attached to the release instead of the copy that GitHub
  keeps, add `--bundle stacktrail-1.0.0.intoto.jsonl`.
- **Code that processes outside data is fuzzed.** Such code gets a libFuzzer
  target with its invariants ([TEST-8](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-8)). The Fuzz workflow
  explores every target nightly with AddressSanitizer and
  UndefinedBehaviorSanitizer; every test run with static libraries
  replays the checked-in corpus and findings, and fails without them.
