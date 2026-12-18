# B7 submission review

- [ ] Confirm which specification governs. B7_Specification_Editable.docx lists getruntime and testruntime as implemented. B7_Specification.pdf and B7_Specification_Updated.docx list getwritecount and testwritecount.
- [ ] Obtain the instructor's exact Deliverable 2 sheet. Check names, IDs, required folder and archive names, report format, screenshots, signatures, deadline and any demonstration requirements against it. The local B7 specification describes project scope.
- [ ] Zohaib Hayat and Yasir Hadi must supply registration IDs and review chapters, patch attribution and shared work. Update the PDF before sign-off. Confirm Abdullah's chapter, recorded evidence and AI assistance disclosure with the group.
- [ ] On a real desktop follow docs/extra-feature.md and report/screenshots/README.md. Check scaling, labels and graphs across tabs. Capture running counts, reload and flush acknowledgments, CRITICAL alerts, pause state, stable counts, resumed progress and Stop while paused. Verify keyboard focus, matching and empty archive searches after completion and Stop. Record actual screenshots and results.
- [ ] Review group logs, patch order and ignored files. Repeat tests from a clean checkout before release. Check the repository and all Git history/config for credentials, private data, hooks and unrelated files before sharing .git. Resolve concerns before packaging.
- [ ] Review staged changes and obtain explicit commit approval. Obtain separate authorization for remote publication, tag, archive and Classroom upload.

## Commands for later use only

From the project root review every change before committing. Keep the intended main branch and verify origin first.

```sh
git status --short --untracked-files=all
git remote -v
git branch --show-current
git add -A
git diff --cached --stat
git diff --cached --check
git diff --cached
# After approval
git commit -m "Prepare B7 integrated pipeline, xv6 patches and group evidence"
git rev-parse HEAD
# Only after final commit approval and release authorization
git tag -a final-submission -m "B7 final submission" HEAD
git rev-parse 'final-submission^{commit}'
git push origin main
git push origin refs/tags/final-submission
```

For a clean ZIP with local history, use an isolated local clone after review. This omits ignored outputs, local secrets in origin configuration and reflogs from the working repository. Confirm the instructor accepts a clone. Requires zip and unzip.

```sh
(
set -eu
test -z "$(git status --porcelain)"
hash=$(git rev-parse HEAD)
test "$hash" = "$(git rev-parse 'final-submission^{commit}')"
out="$PWD/../B7-$hash.zip"
test ! -e "$out"
tmp=$(mktemp -d)
git clone --no-local . "$tmp/B7"
cd "$tmp/B7"
git remote remove origin
test "$(git rev-parse HEAD)" = "$hash"
git fsck --full
cd ..
zip -qr "$out" B7
unzip -tq "$out"
unzip -Z1 "$out" | grep -Fx B7/.git/HEAD
)
```

## Classroom

Open the correct course and Deliverable 2 assignment. Confirm whether one group upload or separate member uploads are required. Attach the verified ZIP and group PDF as directed. Provide the accessible repository URL, tag, full commit hash and confirmed member details. Check attachments and instructor access. Only the authorized submitter should click Turn in and save the receipt.
