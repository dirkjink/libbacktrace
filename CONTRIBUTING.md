# Contributing

Changes come as pull requests against `master`. The required checks are
the job "Build" of the Build workflow, which passes only if every job of
that workflow passes, apart from the dependency scan, and the jobs "Build
site" and "Build site (MkDocs)" of the Docs workflow.

**The rules** are in the specification, each with an ID and what enforces
it: [docs/spec/](https://dirkjink.github.io/cmake-canonical/spec/). Cite a rule by its ID (`CODE-9`),
not by a section title. The most important ones on one page:
[CONVENTION.md](CONVENTION.md). The rules for the code are in
[docs/spec/code.md](https://dirkjink.github.io/cmake-canonical/spec/code/) and
[docs/spec/quality.md](https://dirkjink.github.io/cmake-canonical/spec/quality/).

**The reasons and procedures** are in the guide, by task:
[docs/guide/](https://dirkjink.github.io/cmake-canonical/guide/). Adding a source file, a directory or a
package: [docs/guide/adding-a-package.md](https://dirkjink.github.io/cmake-canonical/guide/adding-a-package/).

**Clone** with `git clone --recurse-submodules`, and run
`git config submodule.recurse true` once, so that `git switch` and `git pull` move
the submodule too.

**Before a pull request**, run at least:

```sh
cmake --workflow --preset ci                      # build and tests, warnings as errors
cmake --preset tidy && cmake --build --preset tidy   # clang-tidy, findings are errors
clang-format --dry-run --Werror $(git ls-files '*.h' '*.c' '*.hpp' '*.cpp')   # clang-format 20, as in CI
codespell
reuse lint                                        # copyright and license of every file
```

How the tests work and how to add one: [testing guide](docs/testing.md).

The pull request template lists what a reviewer checks. Every new test
carries a rationale block ([TEST-7](https://dirkjink.github.io/cmake-canonical/spec/testing/#test-7)); a rule
that a change sets up or moves goes into the specification, and
everywhere else cites its ID.

**A release** starts with a pull request that sets the version in the top-level
`CMakeLists.txt` and in `vcpkg.json` and adds the release notes in
`docs/releases/`. Then push the tag, for example `v1.0.0`, on the merged commit in
`master`: the workflow [release.yml](.github/workflows/release.yml) prepares a
draft with the source archive, the SBOM and the provenance. Check the draft,
replace its generated notes with those from `docs/releases/`, and publish it. The
workflow does not replace the assets of a published release. To try the workflow,
use a tag such as `v1.0.0-rc.1` and delete the draft and the tag afterwards.

**License:** by contributing, you agree that your contribution is under the
license of this project ([LICENSE](LICENSE)). You keep your copyright and
may add a line of your own to the header of the files you change; every new
file starts with such a header
([docs/guide/licensing.md](https://dirkjink.github.io/cmake-canonical/guide/licensing/)).

**Security problems** are not reported as issues: [SECURITY.md](SECURITY.md).
