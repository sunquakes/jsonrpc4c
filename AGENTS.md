# AGENTS

This repository is the C++ sibling of [sunquakes/jsonrpc4go](https://github.com/sunquakes/jsonrpc4go).
When in doubt about intended behavior, consult the Go reference implementation:
wire format, error codes, dispatch rules, framing and option semantics must stay
compatible so clients and servers can interoperate across languages.

## README Synchronization

After modifying or adding any function, update the README in the same change.

1. Update both `README.md` and `README_ZH.md` so the English and Chinese
   versions stay in sync.
2. Keep every affected section current: API usage examples (server and
   client), code snippets, and comments that describe the changed behavior.
3. If an example under `examples/` demonstrates a changed or added function,
   update the example and mirror it in the README so the two never diverge.
4. If the change alters the public API surface (headers under
   `include/jsonrpc4c/`), note it in `CHANGELOG.md` under `## [Unreleased]`
   as part of the same edit.
5. Documentation must match the implementation: mention only behavior that
   actually exists. If a capability is partial or has a known limitation,
   state it explicitly. Every code snippet in the README must compile against
   the current tree (`g++ -std=c++17 -Iinclude -fsyntax-only` is enough for
   fragments).

## Build and Test Workflow

After adding or changing C++ code, always verify with the full pipeline:

1. Configure and build: `cmake -S . -B build && cmake --build build -j`.
2. Run the tests: `ctest --test-dir build --output-on-failure` (or
   `./build/test/jsonrpc4c_test`). Every new feature needs a test in
   `test/tcp_test.cc`.
3. Smoke-test the examples when server or client behavior changed: start
   `./build/examples/tcp-server-example` and run
   `./build/examples/tcp-client-example` against it.
4. Keep the code C++17-only (see `CMAKE_CXX_STANDARD`); do not introduce
   dependencies outside the vendored `include/boost` tree.

The same commands are wired as VS Code tasks in `.vscode/tasks.json`
(`Configure`, `Build`, `Test`, `Run Examples`, `Clean`).

## Versioning

Determine the next version from the latest released tag before preparing a
release. This is a C++ library, so tags use the plain `x.y.z` form (no `v`
prefix) and `CHANGELOG.md` headings match them exactly.

1. **Find the latest tag.** Run
   `git fetch --tags origin` and then
   `git ls-remote --tags origin | sed 's#.*refs/tags/##' | grep -E '^[0-9]+\.[0-9]+\.[0-9]+$' | sort -V | tail -1`.
   Use `ls-remote` rather than `git describe` because sandbox checkouts are
   often shallow and cannot walk back to older tags.
2. **Inspect what changed since that tag.** Run
   `git log --oneline <tag>..development` and
   `git diff <tag>..development -- 'include/*.h' 'src/*.cc'`.
3. **Apply semantic versioning.**
   - **major** (`x.0.0`): breaking change - a public symbol is removed or
     renamed, a header changes its include path, or the wire format breaks
     compatibility with jsonrpc4go.
   - **minor** (`x.y.0`): backwards-compatible new functionality - a new
     public class, method, or option that users can adopt.
   - **patch** (`x.y.z`): everything else - `fix`, `refactor`, `perf`,
     `docs`, `test`, `build`, `ci`, and dependency bumps.
4. **Confirm against the public surface.** Run
   `git diff <tag>..development -- 'include/'`. Added public symbols only
   mean minor; any removed or changed symbol means major; no public changes
   means patch.
5. **Carry the result into `CHANGELOG.md`.** The new heading must match the
   tag exactly, for example `## [X.Y.Z] - YYYY-MM-DD`.

## Releasing

When the user defines a release version (`x.y.z`), execute these steps in this
exact order. Do not stop halfway and do not reorder them:

1. **Add the changelog entry.** Update `CHANGELOG.md`: rename the
   `## [Unreleased]` heading to `## [x.y.z] - YYYY-MM-DD`, keep the
   accumulated sections (do not use placeholder text), and add a fresh empty
   `## [Unreleased]` heading on top. If the file has no `## [Unreleased]`
   heading yet, add one above the newest release.
2. **Commit and push to `development`.** Commit the release preparation as
   `chore: release version x.y.z` and push it (`git push origin development`).
3. **Create and merge the pull request to `main`.** The `gh` CLI is installed
   and authenticated as `sunquakes`. Run
   `gh pr create --base main --head development --title "chore: release version x.y.z" --body "..."`
   and merge the new PR with `gh pr merge <number> --merge`.
4. **Create the tag on `main`.** After the PR is merged, switch to `main`,
   pull, and create a lightweight tag `x.y.z` on the merge commit
   (`git tag x.y.z`). Stash unrelated local edits first if `git pull` refuses
   to run.
5. **Push the tag to the remote.** `git push origin x.y.z`. This repository
   has no tag-triggered release workflow, so the tag itself is the release
   artifact. Verify that the `C++` workflow run triggered by the release PR
   merge on `main` completed successfully.

Never create or push a release tag before the code is merged to `main`, never
tag from `development`, and never publish a release manually.

## Pull Requests

Do the work on a temporary branch and clean it up once the pull request is
merged. Never leave a merged temporary branch behind:

1. Commit on a temporary branch (for example `tmp/<short-slug>`) and open the
   pull request against `main`.
2. Merge it with `gh pr merge <number> --merge --delete-branch` so the
   temporary branch is removed from the remote and the local checkout in one
   step.
3. If the branch still exists after the merge, delete it manually:
   `git push origin --delete <branch>` and `git branch -D <branch>`.

This also applies to temporary branches left behind by earlier merges: remove
them as soon as you notice them.

## Commit Messages

Follow `.trae/rules/git-commit-message.md`: Conventional Commits, English
only, imperative mood, subject under 50 characters.
