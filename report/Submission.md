# B7 submission review

- [ ] Confirm which specification governs. B7_Specification_Editable.docx lists getruntime and testruntime as implemented. B7_Specification.pdf and B7_Specification_Updated.docx list getwritecount and testwritecount.
- [ ] Obtain the instructor's exact Deliverable 2 sheet. Check names, IDs, required folder and archive names, report format, screenshots, signatures, deadline and any demonstration requirements against it. The local B7 specification describes project scope.
- [ ] Zohaib Hayat and Yasir Hadi must supply registration IDs and review chapters, patch attribution and shared work. Update the PDF before sign-off. Confirm Abdullah's chapter, recorded evidence and AI assistance disclosure with the group.
- [ ] Confirm whether member1.patch and member2.patch need individual git format-patch mailboxes and whether member3.patch may be scoped to a shared commit. Verify scheduler attribution with the group.
- [x] Abdullah reported a flush acknowledgment, cache rates, Pause, Resume to completion, a separate Stop after Pause and a B-3 match after restart and completion. See the Storage chapter for counts.
- [ ] Check desktop scaling, graph labels, keyboard focus, reload, CRITICAL alerts, stable paused counts and empty searches. Verify manual search in the same session after Stop. Automation covers that case. Capture real screenshots including the previously observed states using report/screenshots/README.md.
- [ ] Review group logs, patch order and ignored files. Repeat tests from a clean checkout before release. Check the repository and all Git history/config for credentials, private data, hooks and unrelated files before sharing .git. Resolve concerns before packaging.
- [ ] Review staged changes and obtain explicit commit approval. Obtain separate authorization for remote publication, tag, archive and Classroom upload.

## Individual patch and submission format

The editable specification assigns getruntime and testruntime to Abdullah. The PDF and Updated DOCX specify getwritecount and testwritecount. The group implemented the runtime version pending instructor confirmation.

Muhammad Abdullah Akram (242788) is the recorded author of 7a532e0. The mailbox patches/member3.patch matches git format-patch -1 7a532e0 --stdout -- xv6/Makefile xv6/kernel xv6/user. It includes ten runtime-related files from a commit that also covers Storage and shared integration.

Apply this mailbox at the project root on 92a49f7. The independent results above cover the earlier xv6/getruntime-242788.patch variant for an xv6 root. The original mailbox checks in report/testing/member3-mailbox.txt predate the current export.

Confirm whether a path-limited export from a shared commit is acceptable. The two scheduler patches are plain diffs. Their individual authorship and any requirement for separate authored commits or format-patch mailboxes remain open.

## Group report sources

Run `python3 report/render.py` from the repository root with ReportLab, PyMuPDF, DejaVu Sans and librsvg/Cairo installed. The renderer uses the preceding section to update the embedded chapter. The individual PDF and Markdown preserve the earlier submission.

Commit `97e5ec2` integrated all three calls. Commit `53745b0` added the revised patches and [collector](../graphs/collector_results.csv), [parser](../graphs/parser_results.csv), [storage](../graphs/storage_results.csv) and [pause](../graphs/pause_results.csv) data. See [verification notes](testing/README.md) for the current combined patch procedure and [QEMU output](testing/combined-53745b0.log).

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
