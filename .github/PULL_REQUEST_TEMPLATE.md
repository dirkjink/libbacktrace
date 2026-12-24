## What

<!-- What does this pull request change? -->

## Why

<!-- Why is the change needed? Link the issue, if any: Fixes #... -->

## Checklist

- [ ] `cmake --workflow --preset ci` passes locally (build and tests, warnings as errors)
- [ ] Behavior changes are covered by tests
- [ ] Formatting (`clang-format --dry-run --Werror`) and spelling (`codespell`) are clean
- [ ] New files carry the license header (`reuse lint`); foreign code keeps its own notices
- [ ] Documentation (README, `docs/`) is updated where needed
- [ ] Rules: every rule this pull request sets up or moves is in `docs/spec/`
      and cited elsewhere by its ID; for every rule ID or `docs/` page cited,
      **did I open it?**
