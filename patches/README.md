# Two equivalent installation routes

* At the root of clean MIT xv6-riscv fa2ddcb7ca87a77af579380a6eafd5aff163b44f apply combined.patch alone using git apply --check then git apply. This is a byte copy of xv6/combined.patch.
* At the project root extracted from 92a49f7 apply member3.patch, member1.patch, member2.patch in that order. These are dependent changes. The original member3 mailbox is unchanged. The other two are plain diffs from xv6/setlogquantum.patch and xv6/setlogpriority.patch with xv6/ added to paths. Numbers indicate assigned scope only. Historical individual authorship remains unconfirmed. No commits were synthesized.

The repository baseline adds five documentation/patch files and drops executable mode on test-xv6.py and user/usys.pl. The latter produces a harmless mode warning. See tests/verify_combined.sh and report/testing/group-xv6.log. Never stack both routes or apply them over the runtime working tree.
