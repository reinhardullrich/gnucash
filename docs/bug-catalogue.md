# GnuCash 5.17 fork bug catalogue

This catalogue describes **119 failure scenarios** addressed in [5.17-fork.1](https://github.com/reinhardullrich/gnucash/releases/tag/5.17-fork.1). It links each observation to the code that changed and records what happened when the fix was checked. The work used AI for auditing, implementation and testing.

The original audit counted 122 cases. [Three are listed separately](#excluded-from-the-bug-count). Several scenarios share a cause or a fix, and some surfaced while testing earlier fork changes. The count measures observed scenarios. It does **not** establish how many distinct bugs remain in upstream GnuCash.

## Where to start

- **Book loss.** [A failed SQLite Save As erased an existing book](#bug-022-failed-save-as-erased-the-destination-book) and [opening an interrupted save could erase accounts even in read-only mode](#bug-014-opening-an-interrupted-save-could-erase-accounts).
- **Incorrect amounts on stock Fedora GnuCash 5.17.** Separate checks reproduced [a 100-fold invoice price error](#bug-091-a-misplaced-decimal-separator-multiplied-the-price-by-100), [digits joined across a control character](#bug-092-filtering-a-control-character-joined-price-digits) and [a purchase that reduced both shares and cash](#bug-093-a-buy-with-a-negative-quantity-reduced-both-cash-and-shares).
- **Duplicate posting.** [Retrying a scheduled payment booked its successful part twice](#bug-097-retrying-an-occurrence-duplicated-a-payment).
- **Desktop crash.** [Closing a report tab during rendering](#bug-028-closing-a-report-tab-crashed-the-gui) exercises the same focus path seen in four crash dumps from stock 5.17. The exact sequence of clicks is unknown.

## Index

| Area | Critical | High | Medium | Total |
|---|---:|---:|---:|---:|
| [SQLite](#sqlite) | 2 | 10 | 4 | 16 |
| [XML](#xml) | 0 | 6 | 0 | 6 |
| [File switching](#file-switching) | 0 | 2 | 0 | 2 |
| [Journal replay](#journal-replay) | 0 | 7 | 2 | 9 |
| [Scheduled transactions](#scheduled-transactions) | 0 | 3 | 0 | 3 |
| [Invoices](#invoices) | 0 | 10 | 1 | 11 |
| [Vouchers](#vouchers) | 0 | 2 | 0 | 2 |
| [Budgets](#budgets) | 0 | 1 | 4 | 5 |
| [Year-end closing](#year-end-closing) | 0 | 2 | 0 | 2 |
| [Transfers and prices](#transfers-and-prices) | 0 | 3 | 0 | 3 |
| [Securities](#securities) | 0 | 8 | 0 | 8 |
| [Numbers](#numbers) | 0 | 2 | 0 | 2 |
| [CSV import](#csv-import) | 0 | 15 | 3 | 18 |
| [CSV export](#csv-export) | 0 | 0 | 1 | 1 |
| [QIF](#qif) | 0 | 23 | 2 | 25 |
| [Reports](#reports) | 0 | 0 | 2 | 2 |
| [Desktop](#desktop) | 0 | 1 | 3 | 4 |
| **All areas** | **2** | **95** | **22** | **119** |

## How to read an entry

**Use disposable books only.** Some checks deliberately interrupt writes, replace files or take over locks. For a persistence check, close the session and reopen the saved book before comparing entries, balances and metadata. For failed writes, check the original and destination independently.

**Impact** is a triage suggestion. Critical means potential loss of an existing book or its accounts. High covers wrong postings, lost edits, unsafe writes and crashes. Medium covers other failures, including incomplete reports, metadata loss and blocked controls. The IDs are local to this catalogue.

**Evidence** comes from the original audit and follow-up checks. Unless a stock build is named, the observation applies to the development sequence in this fork. The commit link opens the patch, which may cover several cases. The file links highlight corrected lines at that exact revision. For 95 cases a related test links to the [release source](https://github.com/reinhardullrich/gnucash/tree/68d2b01052826971b128da7e846a4f55e2c5da60). A test can cover part of the scenario, such as the parser or the save operation.

**Source comparison** uses [upstream stable at `19c6b0bd09`](https://github.com/Gnucash/gnucash/commit/19c6b0bd09e5e10c88dfbc3a6b065fd696270a31) on 11 December 2026. For 41 cases marked **Files match**, every linked implementation file immediately before its fix was byte-for-byte identical to that upstream revision. **Files differ** means at least one file differed, sometimes because of earlier work in this fork. Neither result proves whether the failure occurs on that upstream build.

## SQLite

### BUG-014 Opening an interrupted save could erase accounts

**Critical** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L112-L145 "bindings/python/tests/test_sqlite_save_retry.py L112-L145")

**Trigger and observed result** — Create conflicting live and backup account tables. Even a read-only open could remove the backup and leave zero live rows.

**Fix and check** — Use a native read-only check and transactional recovery. Read-only files and journals stayed byte-identical. Conflicts preserved both tables.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-backend-dbi.cpp` L421–440](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L421-L440 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L421-L440") · [`gnc-dbisqlconnection.cpp` L620–637](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-dbisqlconnection.cpp#L620-L637 "libgnucash/backend/dbi/gnc-dbisqlconnection.cpp L620-L637")

### BUG-022 Failed Save As erased the destination book

**Critical** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L523-L558 "bindings/python/tests/test_sqlite_save_retry.py L523-L558")

**Trigger and observed result** — Use two different SQLite books. Confirm overwrite and limit the destination file size so the replacement cannot finish. Save As failed and only the lock table remained.

**Fix and check** — Defer replacement until the transaction can protect it. Under the same forced failure each book reopened with its original transaction.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`gnc-backend-dbi.cpp` L1044–1063](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1044-L1063 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1044-L1063") · [`gnc-backend-dbi.cpp` L1301–1318](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1301-L1318 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1301-L1318")

### BUG-002 A blocked commit marked an edit saved

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L62-L94 "bindings/python/tests/test_sqlite_save_retry.py L62-L94")

**Trigger and observed result** — Hold a read transaction on a second SQLite connection and edit an account description. After the failed commit, the book appeared clean. Reopening showed the old description.

**Fix and check** — Keep the edit pending. Release the reader, retry Save and reopen. The new text persisted and the lock table was empty.

[commit `e9deacf0ec`](https://github.com/reinhardullrich/gnucash/commit/e9deacf0ec2179081fdca6864d8e114a7d82796a) · [`gnc-sql-backend.cpp` L482–496](https://github.com/reinhardullrich/gnucash/blob/e9deacf0ec2179081fdca6864d8e114a7d82796a/libgnucash/backend/sql/gnc-sql-backend.cpp#L482-L496 "libgnucash/backend/sql/gnc-sql-backend.cpp L482-L496") · [`gnc-sql-backend.cpp` L505–518](https://github.com/reinhardullrich/gnucash/blob/e9deacf0ec2179081fdca6864d8e114a7d82796a/libgnucash/backend/sql/gnc-sql-backend.cpp#L505-L518 "libgnucash/backend/sql/gnc-sql-backend.cpp L505-L518")

### BUG-004 Saving a second account hid a failed edit

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L202-L221 "bindings/python/tests/test_sqlite_save_retry.py L202-L221")

**Trigger and observed result** — Block a write to A, release the writer, then edit B and save. Only B’s new value survived reopening.

**Fix and check** — Track failed objects and retry them before clearing the dirty flag. Both descriptions survived reopening.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-sql-backend.cpp` L533–547](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/sql/gnc-sql-backend.cpp#L533-L547 "libgnucash/backend/sql/gnc-sql-backend.cpp L533-L547") · [`gnc-sql-backend.cpp` L681–686](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/sql/gnc-sql-backend.cpp#L681-L686 "libgnucash/backend/sql/gnc-sql-backend.cpp L681-L686")

### BUG-005 A full save committed a book without its prices

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L488-L508 "bindings/python/tests/test_sqlite_save_retry.py L488-L508")

**Trigger and observed result** — Force one price insertion to fail while saving a new book. The database contained accounts but zero prices and the book appeared saved.

**Fix and check** — Check each writer and roll back the entire save on failure. The failed book stayed dirty and the control saved one price.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-sql-backend.cpp` L596–608](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/sql/gnc-sql-backend.cpp#L596-L608 "libgnucash/backend/sql/gnc-sql-backend.cpp L596-L608") · [`gnc-sql-backend.cpp` L627–633](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/sql/gnc-sql-backend.cpp#L627-L633 "libgnucash/backend/sql/gnc-sql-backend.cpp L627-L633")

### BUG-011 Retry overwrote another writer’s saved code

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L244-L268 "bindings/python/tests/test_sqlite_save_retry.py L244-L268")

**Trigger and observed result** — While a description edit is blocked, change the same account’s code from another connection. Retrying Save erased the external code.

**Fix and check** — Compare database versions inside the transaction. Retry reported a conflict, the local edit stayed dirty and the external code survived.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-backend-dbi.cpp` L876–881](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L876-L881 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L876-L881") · [`gnc-backend-dbi.cpp` L1170–1178](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1170-L1178 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1170-L1178")

### BUG-013 Recovery dropped indexes and triggers

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L291-L326 "bindings/python/tests/test_sqlite_save_retry.py L291-L326")

**Trigger and observed result** — Add a unique index and an update trigger. Force a blocked save followed by recovery. Both objects disappeared.

**Fix and check** — Restore schema definitions in the transaction. A duplicate was refused and the trigger fired once. Forced restoration failure rolled back.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-backend-dbi.cpp` L1085–1096](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1085-L1096 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1085-L1096") · [`gnc-backend-dbi.cpp` L1180–1191](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1180-L1191 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1180-L1191")

### BUG-017 An old session overwrote a newer edit

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L222-L242 "bindings/python/tests/test_sqlite_save_retry.py L222-L242")

**Trigger and observed result** — Let a second process take the lock, change an account code and quit. Change the description in the older session. Saving reverted the code.

**Fix and check** — Check the snapshot before writing. The stale edit remained unsaved and reopening preserved the other process’s code.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-sql-backend.cpp` L754–763](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/sql/gnc-sql-backend.cpp#L754-L763 "libgnucash/backend/sql/gnc-sql-backend.cpp L754-L763")

### BUG-020 A conflicting write discarded a transaction edit

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L424-L451 "bindings/python/tests/test_sqlite_save_retry.py L424-L451")

**Trigger and observed result** — Change a transaction description while another connection commits a competing change. The local transaction edit could be lost.

**Fix and check** — Retain the in-memory change for recovery. Save As preserved it in a copy while the original retained the competing edit.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-backend-dbi.cpp` L887–903](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L887-L903 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L887-L903")

### BUG-023 Cancelling Save As discarded a pending description

**High** · Files differ

**Trigger and observed result** — Block a transaction edit, release the lock, then decline overwrite in Save As. The unsaved flag disappeared and a later Save lost the edit.

**Fix and check** — Skip the redundant reload of an already loaded SQLite book. Cancelling kept the dirty flag and ordinary Save persisted the description.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`gnc-backend-dbi.cpp` L1117–1126](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1117-L1126 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1117-L1126")

### BUG-024 Save As resurrected a deleted transaction

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L402-L422 "bindings/python/tests/test_sqlite_save_retry.py L402-L422")

**Trigger and observed result** — Delete a €100 transaction during lock contention. Release the lock and save a copy. The deleted transaction reappeared in the copy.

**Fix and check** — Preserve pending deletions during the same reload check as [BUG-023](#bug-023-cancelling-save-as-discarded-a-pending-description). The copy reopened without the transaction.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`gnc-backend-dbi.cpp` L1117–1126](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1117-L1126 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1117-L1126")

### BUG-095 The register allowed a second reversal after reopening

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L386-L401 "bindings/python/tests/test_sqlite_save_retry.py L386-L401")

**Trigger and observed result** — Reverse a €125 credit from a €100 balance, reopen SQLite and reverse the original again. The balance fell from −€25 to −€150.

**Fix and check** — Commit the original transaction’s reversal link. A second request found the existing reversal and the balance stayed at −€25, matching XML.

[commit `d5307c2e63`](https://github.com/reinhardullrich/gnucash/commit/d5307c2e6323b9378c42bba9b0e6cb1a09fc4e3b) · [`Transaction.cpp` L2621–2625](https://github.com/reinhardullrich/gnucash/blob/d5307c2e6323b9378c42bba9b0e6cb1a09fc4e3b/libgnucash/engine/Transaction.cpp#L2621-L2625 "libgnucash/engine/Transaction.cpp L2621-L2625")

### BUG-006 Closing a blocked book left a stale lock

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L271-L290 "bindings/python/tests/test_sqlite_save_retry.py L271-L290")

**Trigger and observed result** — Keep a reader open through a failed commit, close the session and release the reader. A normal open still reported a locked book.

**Fix and check** — Check the lock deletion result before completing Close. Releasing the reader and retrying left zero lock rows.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-dbisqlconnection.cpp` L176–192](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-dbisqlconnection.cpp#L176-L192 "libgnucash/backend/dbi/gnc-dbisqlconnection.cpp L176-L192") · [`gnc-backend-dbi.cpp` L914–926](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L914-L926 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L914-L926")

### BUG-018 Recovery broke reporting views

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L291-L326 "bindings/python/tests/test_sqlite_save_retry.py L291-L326")

**Trigger and observed result** — Create a view and another view that selects from it. Trigger a recovery rewrite. Queries against the views failed.

**Fix and check** — Rebuild views and resolve their dependencies before commit. Both views could be queried after reopening.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-backend-dbi.cpp` L1085–1091](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1085-L1091 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1085-L1091") · [`gnc-backend-dbi.cpp` L1132–1143](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L1132-L1143 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L1132-L1143")

### BUG-021 Read-only loading mixed database versions

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L156-L181 "bindings/python/tests/test_sqlite_save_retry.py L156-L181")

**Trigger and observed result** — In write-ahead logging mode, commit an update from another connection during a read-only load. Later reads could see newer values.

**Fix and check** — Hold one snapshot for the load. The reader saw a consistent version and released the snapshot afterward.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-backend-dbi.cpp` L450–467](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L450-L467 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L450-L467")

### BUG-102 An empty lot disappeared on reopening

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L374-L385 "bindings/python/tests/test_sqlite_save_retry.py L374-L385")

**Trigger and observed result** — Create a new lot and save without adding splits. The lot did not reappear under the selected account.

**Fix and check** — Commit the account association explicitly. The lot reopened under the correct account with zero splits.

[commit `7248f28485`](https://github.com/reinhardullrich/gnucash/commit/7248f2848566aaabe0b1298116ec15acb5f3e03f) · [`gnc-lot.cpp` L407–415](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/engine/gnc-lot.cpp#L407-L415 "libgnucash/engine/gnc-lot.cpp L407-L415")

[Back to index](#index)

## XML

### BUG-008 A short backup write looked successful

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/backend/xml/test/gtest-load-save-files.cpp#L82-L95 "libgnucash/backend/xml/test/gtest-load-save-files.cpp L82-L95")

**Trigger and observed result** — Force the XML backup copy to accept only 1,100 of 1,500 bytes. The copy routine reported success.

**Fix and check** — Continue after short writes and fail if the copy cannot finish. The truncated-copy test now reports failure.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-xml-backend.cpp` L582–599](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/xml/gnc-xml-backend.cpp#L582-L599 "libgnucash/backend/xml/gnc-xml-backend.cpp L582-L599")

### BUG-019 Failed account export damaged the previous file

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_session.py#L93-L115 "bindings/python/tests/test_session.py L93-L115")

**Trigger and observed result** — Limit chart-of-accounts output to 256 bytes and export over a valid file. The incomplete output could replace it.

**Fix and check** — Write to a temporary file and check close before renaming. The previous bytes survived, and a failed first export left no partial file.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-xml-backend.cpp` L355–385](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/backend/xml/gnc-xml-backend.cpp#L355-L385 "libgnucash/backend/xml/gnc-xml-backend.cpp L355-L385")

### BUG-026 A displaced XML writer overwrote a newer book

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_session.py#L132-L161 "bindings/python/tests/test_session.py L132-L161")

**Trigger and observed result** — Take over the lock in a second session, edit B and save. Edit A in the first session and save. B reverted.

**Fix and check** — Verify lock ownership at replacement. The stale session’s save failed and the new owner’s edit and lock survived.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`gnc-xml-backend.cpp` L139–153](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/xml/gnc-xml-backend.cpp#L139-L153 "libgnucash/backend/xml/gnc-xml-backend.cpp L139-L153") · [`gnc-xml-backend.cpp` L434–448](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/xml/gnc-xml-backend.cpp#L434-L448 "libgnucash/backend/xml/gnc-xml-backend.cpp L434-L448")

### BUG-027 A read-only XML session could write

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_session.py#L132-L154 "bindings/python/tests/test_session.py L132-L154")

**Trigger and observed result** — Open through the bindings with `SESSION_READ_ONLY`, edit an account and call Save. The original XML file changed.

**Fix and check** — Carry read-only state through loading and refuse the write. The original file remained byte-identical.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`gnc-xml-backend.cpp` L377–380](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/xml/gnc-xml-backend.cpp#L377-L380 "libgnucash/backend/xml/gnc-xml-backend.cpp L377-L380") · [`gnc-xml-backend.cpp` L397–410](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/libgnucash/backend/xml/gnc-xml-backend.cpp#L397-L410 "libgnucash/backend/xml/gnc-xml-backend.cpp L397-L410")

### BUG-047 Two saves in one second collided on a backup name

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_session.py#L64-L92 "bindings/python/tests/test_session.py L64-L92")

**Trigger and observed result** — Save multiple versions within one clock second. The timestamp was reused and a later save failed.

**Fix and check** — Allocate a distinct backup name on collision. Both hard-link and copy tests recovered versions of €100, €125 and €150 with €175 in the active book.

[commit `4767c1d911`](https://github.com/reinhardullrich/gnucash/commit/4767c1d911b0e6bcb9b5842f5541b43020761e62) · [`gnc-xml-backend.cpp` L702–716](https://github.com/reinhardullrich/gnucash/blob/4767c1d911b0e6bcb9b5842f5541b43020761e62/libgnucash/backend/xml/gnc-xml-backend.cpp#L702-L716 "libgnucash/backend/xml/gnc-xml-backend.cpp L702-L716")

### BUG-050 Retention deleted the backup just created

**High** · Files differ

**Trigger and observed result** — With seven-day retention, save a 20-day-old book for the first time using a hard-linked backup. The link inherited the old modification date and was immediately removed.

**Fix and check** — Check the backup timestamp in its filename. The backup reopened at €100 and the current book at €125. Expired backups were still removed.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`gnc-xml-backend.cpp` L928–943](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/libgnucash/backend/xml/gnc-xml-backend.cpp#L928-L943 "libgnucash/backend/xml/gnc-xml-backend.cpp L928-L943")

[Back to index](#index)

## File switching

### BUG-029 Cross-format Save As bypassed an active writer

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L617-L637 "bindings/python/tests/test_sqlite_save_retry.py L617-L637")

**Trigger and observed result** — Keep an XML book open and overwrite its path as SQLite from another process. The first writer’s next save silently replaced the new book.

**Fix and check** — Respect the other format’s lock during replacement. Both conversion directions protected active writers and succeeded on closed books.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`gnc-backend-dbi.cpp` L964–976](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/libgnucash/backend/dbi/gnc-backend-dbi.cpp#L964-L976 "libgnucash/backend/dbi/gnc-backend-dbi.cpp L964-L976") · [`gnc-xml-backend.cpp` L61–87](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/libgnucash/backend/xml/gnc-xml-backend.cpp#L61-L87 "libgnucash/backend/xml/gnc-xml-backend.cpp L61-L87")

### BUG-030 A failed source switch still replaced the target

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_sqlite_save_retry.py#L598-L615 "bindings/python/tests/test_sqlite_save_retry.py L598-L615")

**Trigger and observed result** — Hold a reader on the SQLite source. Confirm Save As over an existing book. Releasing the source lock failed after the destination had changed.

**Fix and check** — Reserve the source before replacing the target. Failure preserved the destination transaction. Retry saved the pending source edit.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`gnc-file.c` L1747–1755](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/gnome-utils/gnc-file.c#L1747-L1755 "gnucash/gnome-utils/gnc-file.c L1747-L1755") · [`gnc-dbisqlconnection.cpp` L177–198](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/libgnucash/backend/dbi/gnc-dbisqlconnection.cpp#L177-L198 "libgnucash/backend/dbi/gnc-dbisqlconnection.cpp L177-L198")

[Back to index](#index)

## Journal replay

### BUG-034 Replay confused transaction currency with account currency

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L40-L47 "gnucash/import-export/log-replay/test-log-replay.cpp L40-L47")

**Trigger and observed result** — Replay a new USD transaction crediting €90 at a value of &#36;100. It credited €100.

**Fix and check** — Record and restore the transaction currency. The recovered split held €90 valued at &#36;100. Ambiguous new transfers in older logs stopped with a diagnostic.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`gnc-log-replay.cpp` L130–163](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/log-replay/gnc-log-replay.cpp#L130-L163 "gnucash/import-export/log-replay/gnc-log-replay.cpp L130-L163") · [`gnc-log-replay.cpp` L174–178](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/log-replay/gnc-log-replay.cpp#L174-L178 "gnucash/import-export/log-replay/gnc-log-replay.cpp L174-L178")

### BUG-035 Replay kept a deleted split

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L49-L58 "gnucash/import-export/log-replay/test-log-replay.cpp L49-L58")

**Trigger and observed result** — Remove a −€40 split and rebalance the remaining two splits. Replay retained the deleted split and added €40 to Imbalance-EUR.

**Fix and check** — Compare the saved split set with the complete edit. Reopening showed the intended two splits.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`gnc-log-replay.cpp` L185–208](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/log-replay/gnc-log-replay.cpp#L185-L208 "gnucash/import-export/log-replay/gnc-log-replay.cpp L185-L208")

### BUG-036 A truncated journal posted half a transfer

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L36-L43 "gnucash/import-export/log-replay/test-log-replay.cpp L36-L43")

**Trigger and observed result** — Cut a €37 transfer log after its first split. Recovery posted the offset to Imbalance-EUR.

**Fix and check** — Require the end marker before committing the record. The interrupted transfer produced no posting and the complete transfer reached the intended account.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`gnc-log-replay.cpp` L93–106](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/log-replay/gnc-log-replay.cpp#L93-L106 "gnucash/import-export/log-replay/gnc-log-replay.cpp L93-L106")

### BUG-044 Recovery lost the ability to undo a void

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L61-L77 "gnucash/import-export/log-replay/test-log-replay.cpp L61-L77")

**Trigger and observed result** — Void a €100 transaction and replay the edit. The amount became zero without the void metadata. Unvoid could not restore it.

**Fix and check** — Journal the former amounts and void details. Replay restored the reason and time, Unvoid recovered €100, and replaying an unvoid cleared the void state.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`TransLog.cpp` L299–310](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/libgnucash/engine/TransLog.cpp#L299-L310 "libgnucash/engine/TransLog.cpp L299-L310") · [`gnc-log-replay.cpp` L248–261](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/log-replay/gnc-log-replay.cpp#L248-L261 "gnucash/import-export/log-replay/gnc-log-replay.cpp L248-L261")

### BUG-045 Multiline text stopped recovery of later edits

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L61-L77 "gnucash/import-export/log-replay/test-log-replay.cpp L61-L77")

**Trigger and observed result** — Save a two-line note followed by a description edit. Replay stopped at the first newline and lost both edits.

**Fix and check** — Escape separators in journal text. The note and the later description survived recovery.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`TransLog.cpp` L218–236](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/libgnucash/engine/TransLog.cpp#L218-L236 "libgnucash/engine/TransLog.cpp L218-L236") · [`TransLog.cpp` L289–298](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/libgnucash/engine/TransLog.cpp#L289-L298 "libgnucash/engine/TransLog.cpp L289-L298")

### BUG-046 Failed Save As diverted later edits to the wrong log

**High** · Files differ

**Trigger and observed result** — Force SQLite Save As to fail and then edit the source. Its journal could recover only the old description.

**Fix and check** — Restore the source journal path on failure. Replaying the source logs into a copy restored the later edit.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`gnc-file.c` L1773–1779](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/gnome-utils/gnc-file.c#L1773-L1779 "gnucash/gnome-utils/gnc-file.c L1773-L1779") · [`gnc-file.c` L1803–1808](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/gnome-utils/gnc-file.c#L1803-L1808 "gnucash/gnome-utils/gnc-file.c L1803-L1808")

### BUG-065 A recovered payment left its invoice unpaid

**High** · Files differ

**Trigger and observed result** — Replay payment of a €100 invoice. Bank and receivables balanced but the invoice still showed €100 due.

**Fix and check** — Record the invoice lot identifier and restore the split association. Replay of a new log left €0 due.

[commit `3d952be39e`](https://github.com/reinhardullrich/gnucash/commit/3d952be39ebbcbef8e1b48668de2d3d1c9275ec8) · [`TransLog.cpp` L314–318](https://github.com/reinhardullrich/gnucash/blob/3d952be39ebbcbef8e1b48668de2d3d1c9275ec8/libgnucash/engine/TransLog.cpp#L314-L318 "libgnucash/engine/TransLog.cpp L314-L318") · [`gnc-log-replay.cpp` L266–272](https://github.com/reinhardullrich/gnucash/blob/3d952be39ebbcbef8e1b48668de2d3d1c9275ec8/gnucash/import-export/log-replay/gnc-log-replay.cpp#L266-L272 "gnucash/import-export/log-replay/gnc-log-replay.cpp L266-L272")

### BUG-037 Cleared notes and memos returned after replay

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L56-L60 "gnucash/import-export/log-replay/test-log-replay.cpp L56-L60")

**Trigger and observed result** — Clear both the transaction note and a split memo. Replay restored their previous text.

**Fix and check** — Apply empty strings as edits. Both fields stayed empty after recovery and reopening.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`gnc-log-replay.cpp` L180–201](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/log-replay/gnc-log-replay.cpp#L180-L201 "gnucash/import-export/log-replay/gnc-log-replay.cpp L180-L201")

### BUG-072 Recovery lost a receipt-link edit

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/log-replay/test-log-replay.cpp#L79-L91 "gnucash/import-export/log-replay/test-log-replay.cpp L79-L91")

**Trigger and observed result** — Change `draft.pdf` to `final.pdf` and edit the description. Replay recovered only the description.

**Fix and check** — Write and restore the document link. A new log recovered the final link. Older logs lack that field.

[commit `3d952be39e`](https://github.com/reinhardullrich/gnucash/commit/3d952be39ebbcbef8e1b48668de2d3d1c9275ec8) · [`TransLog.cpp` L314–318](https://github.com/reinhardullrich/gnucash/blob/3d952be39ebbcbef8e1b48668de2d3d1c9275ec8/libgnucash/engine/TransLog.cpp#L314-L318 "libgnucash/engine/TransLog.cpp L314-L318") · [`gnc-log-replay.cpp` L245–250](https://github.com/reinhardullrich/gnucash/blob/3d952be39ebbcbef8e1b48668de2d3d1c9275ec8/gnucash/import-export/log-replay/gnc-log-replay.cpp#L245-L250 "gnucash/import-export/log-replay/gnc-log-replay.cpp L245-L250")

[Back to index](#index)

## Scheduled transactions

### BUG-038 SQLite forgot a postponed occurrence

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/backend/dbi/test/test-dbi-stuff.cpp#L140-L165 "libgnucash/backend/dbi/test/test-dbi-stuff.cpp L140-L165")

**Trigger and observed result** — Postpone 5 December 2031, save and reopen. The schedule advanced but the postponed list was empty.

**Fix and check** — Store each deferred date with its counters. Postponement and later removal both persisted. The XML control kept the date.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`gnc-schedxaction-sql.cpp` L113–132](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/libgnucash/backend/sql/gnc-schedxaction-sql.cpp#L113-L132 "libgnucash/backend/sql/gnc-schedxaction-sql.cpp L113-L132") · [`gnc-schedxaction-sql.cpp` L189–209](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/libgnucash/backend/sql/gnc-schedxaction-sql.cpp#L189-L209 "libgnucash/backend/sql/gnc-schedxaction-sql.cpp L189-L209")

### BUG-097 Retrying an occurrence duplicated a payment

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/app-utils/test/test-sx.cpp#L276-L317 "libgnucash/app-utils/test/test-sx.cpp L276-L317")

**Trigger and observed result** — Use two transactions in one occurrence. Break the first formula and let the second transfer 456 units. The valid transfer posted but the occurrence stayed due. Retrying posted it again.

**Fix and check** — Prepare all transactions before committing any. Two failed attempts posted nothing. Correcting the formula posted 123 and 456 exactly once each.

[commit `7248f28485`](https://github.com/reinhardullrich/gnucash/commit/7248f2848566aaabe0b1298116ec15acb5f3e03f) · [`gnc-sx-instance-model.c` L1396–1416](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/app-utils/gnc-sx-instance-model.c#L1396-L1416 "libgnucash/app-utils/gnc-sx-instance-model.c L1396-L1416") · [`gnc-sx-instance-model.c` L1483–1499](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/app-utils/gnc-sx-instance-model.c#L1483-L1499 "libgnucash/app-utils/gnc-sx-instance-model.c L1483-L1499")

### BUG-098 Booking a postponed occurrence shortened the schedule

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/app-utils/test/test-sx.cpp#L292-L319 "libgnucash/app-utils/test/test-sx.cpp L292-L319")

**Trigger and observed result** — With December, January and February left, postpone December, reopen and then book it. February disappeared.

**Fix and check** — Remove the deferred occurrence without advancing the schedule a second time. January and February remained and each of the three posted once.

[commit `7248f28485`](https://github.com/reinhardullrich/gnucash/commit/7248f2848566aaabe0b1298116ec15acb5f3e03f) · [`gnc-sx-instance-model.c` L1475–1481](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/app-utils/gnc-sx-instance-model.c#L1475-L1481 "libgnucash/app-utils/gnc-sx-instance-model.c L1475-L1481") · [`gnc-sx-instance-model.c` L1501–1507](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/app-utils/gnc-sx-instance-model.c#L1501-L1507 "libgnucash/app-utils/gnc-sx-instance-model.c L1501-L1507")

[Back to index](#index)

## Invoices

### BUG-033 Unreadable invoice fields posted as zero

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L13-L67 "gnucash/import-export/bi-import/test-invoice-import.cpp L13-L67")

**Trigger and observed result** — Import a price of `25.0O` ending in a letter, or a quantity of `2 units`. Each created a zero-value line.

**Fix and check** — Validate both fields before creating the invoice. The errors identified the rows and the valid two-by-25 invoice reopened at 50.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`dialog-bi-import.c` L474–489](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/bi-import/dialog-bi-import.c#L474-L489 "gnucash/import-export/bi-import/dialog-bi-import.c L474-L489")

### BUG-039 Closing the update prompt approved an invoice change

**High** · Files differ

**Trigger and observed result** — Import an update to a €50 invoice and close the prompt using the window control. It became €125.

**Fix and check** — Update only with explicit approval. Closing retained €50 while a separate €12 invoice imported normally.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`dialog-bi-import.c` L781–789](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/bi-import/dialog-bi-import.c#L781-L789 "gnucash/import-export/bi-import/dialog-bi-import.c L781-L789")

### BUG-040 A long CSV line dropped an invoice item

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L72-L99 "gnucash/import-export/bi-import/test-invoice-import.cpp L72-L99")

**Trigger and observed result** — Use a 1,350-character description on the €75 middle line of a €100 invoice. The invoice reopened at €25.

**Fix and check** — Read complete lines. All three items remained and the invoice reopened at €100.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`dialog-bi-import.c` L154–173](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/bi-import/dialog-bi-import.c#L154-L173 "gnucash/import-export/bi-import/dialog-bi-import.c L154-L173")

### BUG-041 A misspelled tax table silently removed tax

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L47-L63 "gnucash/import-export/bi-import/test-invoice-import.cpp L47-L63")

**Trigger and observed result** — Import a taxable €100 line using a misspelled 20% tax table name. The invoice posted for €100.

**Fix and check** — Resolve the named table before posting. The typo blocked the invoice and the correct table yielded €120.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`dialog-bi-import.c` L491–499](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/bi-import/dialog-bi-import.c#L491-L499 "gnucash/import-export/bi-import/dialog-bi-import.c L491-L499")

### BUG-048 A quoted newline dropped an invoice item

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L101-L133 "gnucash/import-export/bi-import/test-invoice-import.cpp L101-L133")

**Trigger and observed result** — Put a newline in the quoted description of the €75 item between €10 and €15 items. Only €25 was posted.

**Fix and check** — Accumulate the complete quoted record. The three lines reopened at €100. An unfinished quote prevented posting.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`dialog-bi-import.c` L190–208](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L190-L208 "gnucash/import-export/bi-import/dialog-bi-import.c L190-L208") · [`dialog-bi-import.c` L279–284](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L279-L284 "gnucash/import-export/bi-import/dialog-bi-import.c L279-L284")

### BUG-054 A four-digit posting year was truncated

**High** · Files differ

**Trigger and observed result** — Import a €120 invoice dated 28 February 2025 under C.UTF-8. It posted in 2020. The US locale control used 2025.

**Fix and check** — Consume the full year before constructing the date. Both locales reopened on 28 February 2025.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`gnc-date.cpp` L722–740](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/libgnucash/engine/gnc-date.cpp#L722-L740 "libgnucash/engine/gnc-date.cpp L722-L740") · [`dialog-bi-import.c` L947–950](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L947-L950 "gnucash/import-export/bi-import/dialog-bi-import.c L947-L950")

### BUG-059 An impossible invoice date rolled into another month

**High** · Files differ

**Trigger and observed result** — Supply 31 February 2025 on a €120 invoice. The importer posted it on 3 March.

**Fix and check** — Check calendar validity for the full input. Invalid dates blocked the invoice and 28 February passed.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`gnc-date.cpp` L742–757](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/libgnucash/engine/gnc-date.cpp#L742-L757 "libgnucash/engine/gnc-date.cpp L742-L757") · [`dialog-bi-import.c` L435–449](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L435-L449 "gnucash/import-export/bi-import/dialog-bi-import.c L435-L449")

### BUG-060 Invalid tax flags changed the invoice total

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L48-L63 "gnucash/import-export/bi-import/test-invoice-import.cpp L48-L63")

**Trigger and observed result** — Use `ues` and `yesterday` as taxable flags on a €100 line with 20% tax. They produced €100 and €120.

**Fix and check** — Match recognized flag values in full. Both invalid inputs stopped the affected invoice.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`dialog-bi-import-helper.c` L30–39](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import-helper.c#L30-L39 "gnucash/import-export/bi-import/dialog-bi-import-helper.c L30-L39") · [`dialog-bi-import.c` L525–532](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L525-L532 "gnucash/import-export/bi-import/dialog-bi-import.c L525-L532")

### BUG-091 A misplaced decimal separator multiplied the price by 100

**High** · Files differ · Reproduced on stock Fedora 5.17 · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L41-L66 "gnucash/import-export/bi-import/test-invoice-import.cpp L41-L66")

**Trigger and observed result** — Under US settings import a unit price of `1,25`. It posted as €125. With German settings the same field posted as €1.25.

**Fix and check** — Validate grouping before parsing. US settings rejected `1,25` and accepted `1.25`. German settings did the reverse.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`dialog-bi-import.c` L300–341](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/bi-import/dialog-bi-import.c#L300-L341 "gnucash/import-export/bi-import/dialog-bi-import.c L300-L341") · [`dialog-bi-import.c` L365–374](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/bi-import/dialog-bi-import.c#L365-L374 "gnucash/import-export/bi-import/dialog-bi-import.c L365-L374")

### BUG-092 Filtering a control character joined price digits

**High** · Files differ · Reproduced on stock Fedora 5.17 · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L134-L144 "gnucash/import-export/bi-import/test-invoice-import.cpp L134-L144")

**Trigger and observed result** — Place U+001F between `1` and `25` in a unit price. Removing the character turned the field into €125.

**Fix and check** — Validate numeric fields before destructive text cleanup. The damaged invoice failed and a separate valid invoice posted at €1.25.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`dialog-bi-import.c` L86–96](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/bi-import/dialog-bi-import.c#L86-L96 "gnucash/import-export/bi-import/dialog-bi-import.c L86-L96") · [`dialog-bi-import.c` L365–374](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/bi-import/dialog-bi-import.c#L365-L374 "gnucash/import-export/bi-import/dialog-bi-import.c L365-L374")

### BUG-053 Quoted text lost internal quotation marks

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/bi-import/test-invoice-import.cpp#L118-L133 "gnucash/import-export/bi-import/test-invoice-import.cpp L118-L133")

**Trigger and observed result** — Import a first-line note containing `PO "A"`. It reopened as `PO A` while the header kept the quotes.

**Fix and check** — Decode CSV quoting once when storing the field. The first-line note retained its quotes.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`dialog-bi-import.c` L69–91](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L69-L91 "gnucash/import-export/bi-import/dialog-bi-import.c L69-L91") · [`dialog-bi-import.c` L235–242](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/bi-import/dialog-bi-import.c#L235-L242 "gnucash/import-export/bi-import/dialog-bi-import.c L235-L242")

[Back to index](#index)

## Vouchers

### BUG-108 Duplicating a voucher moved card expenses to employee payables

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/engine/test/utest-Entry.c#L126-L150 "libgnucash/engine/test/utest-Entry.c L126-L150")

**Trigger and observed result** — Duplicate a voucher with €75 paid by company card and €10 in cash. Posting the copy assigned all €85 to the employee.

**Fix and check** — Copy the payment type on each entry. Both vouchers posted €75 to the card and €10 to employee payables.

[commit `fab52039c9`](https://github.com/reinhardullrich/gnucash/commit/fab52039c9881f057b8aafc220cb2cddf38f9303) · [`gncEntry.c` L879–887](https://github.com/reinhardullrich/gnucash/blob/fab52039c9881f057b8aafc220cb2cddf38f9303/libgnucash/engine/gncEntry.c#L879-L887 "libgnucash/engine/gncEntry.c L879-L887")

### BUG-111 A foreign-currency company card received zero

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_business.py#L86-L129 "bindings/python/tests/test_business.py L86-L129")

**Trigger and observed result** — Post a €75 voucher charge to a USD card at &#36;1.20 per euro. The card balance remained &#36;0.

**Fix and check** — Include the card currency and obtain the rate before posting. The charge reopened at −&#36;90. A €2 extra charge became −&#36;2.40.

[commit `25b40a6139`](https://github.com/reinhardullrich/gnucash/commit/25b40a6139f974a557b00ed146b9df976e81d74d) · [`gncInvoice.c` L1346–1363](https://github.com/reinhardullrich/gnucash/blob/25b40a6139f974a557b00ed146b9df976e81d74d/libgnucash/engine/gncInvoice.c#L1346-L1363 "libgnucash/engine/gncInvoice.c L1346-L1363") · [`gncInvoice.c` L1476–1494](https://github.com/reinhardullrich/gnucash/blob/25b40a6139f974a557b00ed146b9df976e81d74d/libgnucash/engine/gncInvoice.c#L1476-L1494 "libgnucash/engine/gncInvoice.c L1476-L1494")

[Back to index](#index)

## Budgets

### BUG-105 All Periods accepted only the leading digits

**High** · Files match

**Trigger and observed result** — Under US settings paste `1 234.56` into All Periods. It replaced every period with 1.00, including an existing 84.55 entry.

**Fix and check** — Require full input in both editors. The partial parse failed and correctly grouped `1,234.56` was accepted.

[commit `48100d3a5f`](https://github.com/reinhardullrich/gnucash/commit/48100d3a5fe92e310f6dea6ec9ef2684b97717d5) · [`gnc-budget-view.c` L1251–1278](https://github.com/reinhardullrich/gnucash/blob/48100d3a5fe92e310f6dea6ec9ef2684b97717d5/gnucash/gnome/gnc-budget-view.c#L1251-L1278 "gnucash/gnome/gnc-budget-view.c L1251-L1278") · [`gnc-plugin-page-budget.cpp` L1209–1216](https://github.com/reinhardullrich/gnucash/blob/48100d3a5fe92e310f6dea6ec9ef2684b97717d5/gnucash/gnome/gnc-plugin-page-budget.cpp#L1209-L1216 "gnucash/gnome/gnc-plugin-page-budget.cpp L1209-L1216")

### BUG-099 Copy Budget lost cell notes

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/engine/test/utest-Budget.c#L47-L72 "libgnucash/engine/test/utest-Budget.c L47-L72")

**Trigger and observed result** — Copy a budget with €84.55 and a note on one cell, plus a note on an empty cell. The amount survived but both notes were absent.

**Fix and check** — Copy notes even when the period lacks an amount. The copied budget retained both notes and €84.55.

[commit `7248f28485`](https://github.com/reinhardullrich/gnucash/commit/7248f2848566aaabe0b1298116ec15acb5f3e03f) · [`gnc-budget.cpp` L347–354](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/engine/gnc-budget.cpp#L347-L354 "libgnucash/engine/gnc-budget.cpp L347-L354")

### BUG-100 SQLite hid stored budget notes

**Medium** · Files match

**Trigger and observed result** — Save notes for a budget and reopen the original. The database held both strings but the editor displayed blank cells.

**Fix and check** — Load note data before caching period amounts. Both original notes were visible after reopening.

[commit `7248f28485`](https://github.com/reinhardullrich/gnucash/commit/7248f2848566aaabe0b1298116ec15acb5f3e03f) · [`gnc-budget-sql.cpp` L329–344](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/libgnucash/backend/sql/gnc-budget-sql.cpp#L329-L344 "libgnucash/backend/sql/gnc-budget-sql.cpp L329-L344")

### BUG-101 Open Budget created a budget in a read-only book

**Medium** · Files match

**Trigger and observed result** — Choose Open Budget with no existing budgets. SQLite and XML books became dirty in memory.

**Fix and check** — Disable creation in read-only mode. An existing budget still opened for viewing and the files stayed byte-identical.

[commit `7248f28485`](https://github.com/reinhardullrich/gnucash/commit/7248f2848566aaabe0b1298116ec15acb5f3e03f) · [`gnc-plugin-budget.c` L106–116](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/gnucash/gnome/gnc-plugin-budget.c#L106-L116 "gnucash/gnome/gnc-plugin-budget.c L106-L116") · [`gnc-plugin-budget.c` L181–189](https://github.com/reinhardullrich/gnucash/blob/7248f2848566aaabe0b1298116ec15acb5f3e03f/gnucash/gnome/gnc-plugin-budget.c#L181-L189 "gnucash/gnome/gnc-plugin-budget.c L181-L189")

### BUG-106 A removed period’s amount and note returned

**Medium** · Files differ

**Trigger and observed result** — Shrink a three-period budget to two and expand it again. The blank third period regained 84.55 and its note after reopening.

**Fix and check** — Delete stored amounts and notes for removed periods. Reopening SQLite and XML kept that period blank.

[commit `48100d3a5f`](https://github.com/reinhardullrich/gnucash/commit/48100d3a5fe92e310f6dea6ec9ef2684b97717d5) · [`gnc-budget.cpp` L471–487](https://github.com/reinhardullrich/gnucash/blob/48100d3a5fe92e310f6dea6ec9ef2684b97717d5/libgnucash/engine/gnc-budget.cpp#L471-L487 "libgnucash/engine/gnc-budget.cpp L471-L487") · [`gnc-budget.cpp` L501–510](https://github.com/reinhardullrich/gnucash/blob/48100d3a5fe92e310f6dea6ec9ef2684b97717d5/libgnucash/engine/gnc-budget.cpp#L501-L510 "libgnucash/engine/gnc-budget.cpp L501-L510")

[Back to index](#index)

## Year-end closing

### BUG-116 Close Book dropped cents from retained earnings

**High** · Files match

**Trigger and observed result** — Close €102.39 into a whole-euro equity account. Income and expenses cleared but retained earnings increased by only €102.

**Fix and check** — Validate the destination precision before posting. The close stopped without entries and a suitable account received €102.39 on retry.

[commit `4434c0f377`](https://github.com/reinhardullrich/gnucash/commit/4434c0f377c6eecaf8071d7f325b73004e06e881) · [`dialog-book-close.c` L147–174](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/gnucash/gnome-utils/dialog-book-close.c#L147-L174 "gnucash/gnome-utils/dialog-book-close.c L147-L174") · [`dialog-book-close.c` L232–246](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/gnucash/gnome-utils/dialog-book-close.c#L232-L246 "gnucash/gnome-utils/dialog-book-close.c L232-L246")

### BUG-117 Close Book selected a nested reserve by name

**High** · Files match

**Trigger and observed result** — Select Retained earnings with a USD descendant under Restricted reserve. A &#36;2.39 credit went to that nested account.

**Fix and check** — Limit the currency account lookup to direct children of the selected equity account. Reopening confirmed the credit under the intended parent.

[commit `4434c0f377`](https://github.com/reinhardullrich/gnucash/commit/4434c0f377c6eecaf8071d7f325b73004e06e881) · [`dialog-book-close.c` L130–144](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/gnucash/gnome-utils/dialog-book-close.c#L130-L144 "gnucash/gnome-utils/dialog-book-close.c L130-L144")

[Back to index](#index)

## Transfers and prices

### BUG-103 Transfer posted an invalid exchange rate

**High** · Files match

**Trigger and observed result** — Transfer €40 to a USD account with a blank rate. The debit posted with a &#36;0 credit. A rate of −1.25 reduced both accounts.

**Fix and check** — Reject blank, zero and negative rates before posting a transfer or quote. A rate of 1.25 credited &#36;50.

[commit `48100d3a5f`](https://github.com/reinhardullrich/gnucash/commit/48100d3a5fe92e310f6dea6ec9ef2684b97717d5) · [`dialog-transfer.cpp` L1450–1477](https://github.com/reinhardullrich/gnucash/blob/48100d3a5fe92e310f6dea6ec9ef2684b97717d5/gnucash/gnome-utils/dialog-transfer.cpp#L1450-L1477 "gnucash/gnome-utils/dialog-transfer.cpp L1450-L1477")

### BUG-112 Moving a quote deleted an unrelated price

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/engine/test/utest-gnc-pricedb.c#L744-L769 "libgnucash/engine/test/utest-gnc-pricedb.c L744-L769")

**Trigger and observed result** — Move a 12 January &#36;10 quote to 13 January at €12. An existing €8 quote on 12 January disappeared.

**Fix and check** — Change the date and currency together. Both the moved quote and the €8 quote survived. Collision checks covered confirmation and cancellation.

[commit `25b40a6139`](https://github.com/reinhardullrich/gnucash/commit/25b40a6139f974a557b00ed146b9df976e81d74d) · [`dialog-price-editor.c` L305–313](https://github.com/reinhardullrich/gnucash/blob/25b40a6139f974a557b00ed146b9df976e81d74d/gnucash/gnome/dialog-price-editor.c#L305-L313 "gnucash/gnome/dialog-price-editor.c L305-L313") · [`gnc-pricedb.cpp` L457–489](https://github.com/reinhardullrich/gnucash/blob/25b40a6139f974a557b00ed146b9df976e81d74d/libgnucash/engine/gnc-pricedb.cpp#L457-L489 "libgnucash/engine/gnc-pricedb.cpp L457-L489")

### BUG-113 The price editor saved nonpositive currency rates

**High** · Files match

**Trigger and observed result** — Edit a EUR/USD rate to blank or −1.25. A €100 valuation became &#36;0 or −&#36;125.

**Fix and check** — Require a positive currency rate. Blank, zero and negative entries left the prior 1.25 rate intact.

[commit `25b40a6139`](https://github.com/reinhardullrich/gnucash/commit/25b40a6139f974a557b00ed146b9df976e81d74d) · [`dialog-price-editor.c` L293–302](https://github.com/reinhardullrich/gnucash/blob/25b40a6139f974a557b00ed146b9df976e81d74d/gnucash/gnome/dialog-price-editor.c#L293-L302 "gnucash/gnome/dialog-price-editor.c L293-L302")

[Back to index](#index)

## Securities

### BUG-104 Cash in lieu used a one-to-one conversion

**High** · Files match

**Trigger and observed result** — Enter &#36;10 cash in lieu with a euro income account and a rate of &#36;1.25 per euro. The split recorded €10 of income.

**Fix and check** — Convert on the split date. The book recorded &#36;10 cash and €8 income. A missing rate left the holding intact.

[commit `48100d3a5f`](https://github.com/reinhardullrich/gnucash/commit/48100d3a5fe92e310f6dea6ec9ef2684b97717d5) · [`assistant-stock-split.c` L365–385](https://github.com/reinhardullrich/gnucash/blob/48100d3a5fe92e310f6dea6ec9ef2684b97717d5/gnucash/gnome/assistant-stock-split.c#L365-L385 "gnucash/gnome/assistant-stock-split.c L365-L385")

### BUG-107 A fractional stock purchase bought zero shares

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/gnome/test/gtest-assistant-stock-transaction.cpp#L232-L248 "gnucash/gnome/test/gtest-assistant-stock-transaction.cpp L232-L248")

**Trigger and observed result** — Enter a &#36;24 purchase of 0.00004 shares in a stock account limited to four decimal places. The purchase posted with no shares.

**Fix and check** — Check exact share precision. Both 0.00004 and 0.00006 were blocked before cash or prices changed. A purchase of 0.0001 passed.

[commit `fab52039c9`](https://github.com/reinhardullrich/gnucash/commit/fab52039c9881f057b8aafc220cb2cddf38f9303) · [`assistant-stock-transaction.cpp` L866–876](https://github.com/reinhardullrich/gnucash/blob/fab52039c9881f057b8aafc220cb2cddf38f9303/gnucash/gnome/assistant-stock-transaction.cpp#L866-L876 "gnucash/gnome/assistant-stock-transaction.cpp L866-L876")

### BUG-109 Negative amounts turned Buy into a sale

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/gnome/test/gtest-assistant-stock-transaction.cpp#L232-L248 "gnucash/gnome/test/gtest-assistant-stock-transaction.cpp L232-L248")

**Trigger and observed result** — Choose Buy for two shares and enter −&#36;24 in both monetary fields. Holdings fell by two shares and cash increased by &#36;24.

**Fix and check** — Constrain sign reversal to fields that allow it. The negative purchase was blocked. A positive &#36;24 purchase added two shares.

[commit `fab52039c9`](https://github.com/reinhardullrich/gnucash/commit/fab52039c9881f057b8aafc220cb2cddf38f9303) · [`assistant-stock-transaction.cpp` L667–678](https://github.com/reinhardullrich/gnucash/blob/fab52039c9881f057b8aafc220cb2cddf38f9303/gnucash/gnome/assistant-stock-transaction.cpp#L667-L678 "gnucash/gnome/assistant-stock-transaction.cpp L667-L678")

### BUG-110 Selling a long position created a short position

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/gnome/test/gtest-assistant-stock-transaction.cpp#L268-L292 "gnucash/gnome/test/gtest-assistant-stock-transaction.cpp L268-L292")

**Trigger and observed result** — Use the long-position Sell option to sell 12 of 10 shares. The reopened holding was −2.

**Fix and check** — Check holdings on the trade date and again at Apply. Selling 12 failed, selling 10 succeeded and an intervening change to eight required correction.

[commit `fab52039c9`](https://github.com/reinhardullrich/gnucash/commit/fab52039c9881f057b8aafc220cb2cddf38f9303) · [`assistant-stock-transaction.cpp` L897–903](https://github.com/reinhardullrich/gnucash/blob/fab52039c9881f057b8aafc220cb2cddf38f9303/gnucash/gnome/assistant-stock-transaction.cpp#L897-L903 "gnucash/gnome/assistant-stock-transaction.cpp L897-L903") · [`assistant-stock-transaction.cpp` L1462–1467](https://github.com/reinhardullrich/gnucash/blob/fab52039c9881f057b8aafc220cb2cddf38f9303/gnucash/gnome/assistant-stock-transaction.cpp#L1462-L1467 "gnucash/gnome/assistant-stock-transaction.cpp L1462-L1467")

### BUG-114 Rounding a capitalized fee created an imbalance

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/gnome/test/gtest-assistant-stock-transaction.cpp#L250-L265 "gnucash/gnome/test/gtest-assistant-stock-transaction.cpp L250-L265")

**Trigger and observed result** — Buy for &#36;24.005 with a &#36;0.005 fee. Cash fell by &#36;24.01, the holding gained &#36;24.02 and Imbalance-USD received −&#36;0.01.

**Fix and check** — Check each monetary component for exact currency precision. The fractional-cent trade failed and &#36;24 plus a &#36;0.01 fee balanced.

[commit `25b40a6139`](https://github.com/reinhardullrich/gnucash/commit/25b40a6139f974a557b00ed146b9df976e81d74d) · [`assistant-stock-transaction.cpp` L1410–1427](https://github.com/reinhardullrich/gnucash/blob/25b40a6139f974a557b00ed146b9df976e81d74d/gnucash/gnome/assistant-stock-transaction.cpp#L1410-L1427 "gnucash/gnome/assistant-stock-transaction.cpp L1410-L1427")

### BUG-115 A full cash-out left the original shares on the books

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/bindings/python/tests/test_account.py#L34-L61 "bindings/python/tests/test_account.py L34-L61")

**Trigger and observed result** — Start with ten shares, distribute −10 and record &#36;10 cash in lieu. Cash was credited but the holding still showed ten shares.

**Fix and check** — Handle a zero ending balance without recalculating prior trades with a zero ratio. The book reopened at zero shares and &#36;10 cash.

[commit `4434c0f377`](https://github.com/reinhardullrich/gnucash/commit/4434c0f377c6eecaf8071d7f325b73004e06e881) · [`Account.cpp` L2291–2306](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/libgnucash/engine/Account.cpp#L2291-L2306 "libgnucash/engine/Account.cpp L2291-L2306")

### BUG-118 A distribution exceeded the position on the split date

**High** · Files differ

**Trigger and observed result** — Reduce a holding of ten by 12, or enter a positive split before the first purchase. The former created −2 shares and the latter recorded a split without a position.

**Fix and check** — Check the balance as of the split date. Both invalid distributions were blocked.

[commit `4434c0f377`](https://github.com/reinhardullrich/gnucash/commit/4434c0f377c6eecaf8071d7f325b73004e06e881) · [`assistant-stock-split.c` L273–285](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/gnucash/gnome/assistant-stock-split.c#L273-L285 "gnucash/gnome/assistant-stock-split.c L273-L285") · [`assistant-stock-split.c` L302–304](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/gnucash/gnome/assistant-stock-split.c#L302-L304 "gnucash/gnome/assistant-stock-split.c L302-L304")

### BUG-119 The stock split assistant rounded a distribution silently

**High** · Files differ

**Trigger and observed result** — Enter 0.00006 shares in a four-decimal account. The assistant recorded 0.0001.

**Fix and check** — Require the entered distribution to fit exactly. The fractional input was rejected before posting.

[commit `4434c0f377`](https://github.com/reinhardullrich/gnucash/commit/4434c0f377c6eecaf8071d7f325b73004e06e881) · [`assistant-stock-split.c` L288–303](https://github.com/reinhardullrich/gnucash/blob/4434c0f377c6eecaf8071d7f325b73004e06e881/gnucash/gnome/assistant-stock-split.c#L288-L303 "gnucash/gnome/assistant-stock-split.c L288-L303")

[Back to index](#index)

## Numbers

### BUG-007 Equivalent scientific prices produced different values

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/engine/test/gtest-gnc-numeric.cpp#L246-L255 "libgnucash/engine/test/gtest-gnc-numeric.cpp L246-L255")

**Trigger and observed result** — Compare `0.1e-2` and `0.100000000000000000e-2`. The latter produced approximately 0.012876 instead of 0.001.

**Fix and check** — Scale the digits with checked arithmetic. Both inputs returned exactly 1/1000. The parser reported overflow for values outside its range.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-numeric.cpp` L173–207](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/engine/gnc-numeric.cpp#L173-L207 "libgnucash/engine/gnc-numeric.cpp L173-L207")

### BUG-012 Grouped scientific prices lost leading digits

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/libgnucash/app-utils/test/gtest-gnc-quotes.cpp#L258-L268 "libgnucash/app-utils/test/gtest-gnc-quotes.cpp L258-L268")

**Trigger and observed result** — Import `1 234,50e-2` or `1'234,50e-2`. The parser returned 2.345.

**Fix and check** — Parse the entire grouped mantissa before applying the exponent. The price database held exactly 12.345.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-numeric.cpp` L340–355](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/engine/gnc-numeric.cpp#L340-L355 "libgnucash/engine/gnc-numeric.cpp L340-L355") · [`gnc-numeric.cpp` L375–380](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/libgnucash/engine/gnc-numeric.cpp#L375-L380 "libgnucash/engine/gnc-numeric.cpp L375-L380")

[Back to index](#index)

## CSV import

### BUG-015 A large positive decimal became negative

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L229-L248 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L229-L248")

**Trigger and observed result** — Import `10000000.000000000000` as a price or transaction amount. A saved price was approximately −8,446,744.07.

**Fix and check** — Parse with checked numeric arithmetic. The saved price was exactly 10,000,000.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-imp-props-tx.cpp` L196–213](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L196-L213 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L196-L213") · [`gnc-imp-props-price.cpp` L66–68](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/import-export/csv-imp/gnc-imp-props-price.cpp#L66-L68 "gnucash/import-export/csv-imp/gnc-imp-props-price.cpp L66-L68")

### BUG-016 The importer accepted a numeric prefix

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L101-L108 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L101-L108")

**Trigger and observed result** — Import `1.2345e3` or decimal-comma `1 234,50`. Results were 1.2345 and 1 respectively.

**Fix and check** — Match the whole field. Both valid inputs produced 1234.50 and malformed suffixes were rejected.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`gnc-imp-props-tx.cpp` L170–191](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L170-L191 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L170-L191") · [`gnc-imp-props-price.cpp` L66–68](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/import-export/csv-imp/gnc-imp-props-price.cpp#L66-L68 "gnucash/import-export/csv-imp/gnc-imp-props-price.cpp L66-L68")

### BUG-073 The last voided transfer became active

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/test/gtest-import-backend.cpp#L203-L222 "gnucash/import-export/test/gtest-import-backend.cpp L203-L222")

**Trigger and observed result** — Import two voided transfers. The first reopened at zero but the final €90 transfer was active.

**Fix and check** — Pass void status through the matcher and apply it at posting. Both reopened voided and Unvoid restored €75 and €90.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`assistant-csv-trans-import.cpp` L2208–2213](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/assistant-csv-trans-import.cpp#L2208-L2213 "gnucash/import-export/csv-imp/assistant-csv-trans-import.cpp L2208-L2213") · [`import-backend.cpp` L910–921](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/import-backend.cpp#L910-L921 "gnucash/import-export/import-backend.cpp L910-L921")

### BUG-074 An unclosed quote swallowed later payments

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/test-tokenizer.cpp#L156-L180 "gnucash/import-export/csv-imp/test/test-tokenizer.cpp L156-L180")

**Trigger and observed result** — Leave a €90 row inside an open quote before a complete €35 row. Only the earlier €75 payment appeared.

**Fix and check** — Stop the import at an unterminated field. The incomplete file no longer posts a partial statement.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-tokenizer-csv.cpp` L148–156](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-tokenizer-csv.cpp#L148-L156 "gnucash/import-export/csv-imp/gnc-tokenizer-csv.cpp L148-L156")

### BUG-076 A zero byte truncated a statement

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/test-tokenizer.cpp#L120-L128 "gnucash/import-export/csv-imp/test/test-tokenizer.cpp L120-L128")

**Trigger and observed result** — Insert a NUL in a file ending with a €90 transfer. The final transfer silently disappeared.

**Fix and check** — Detect NUL after decoding. Import stopped and the original €100 balance survived.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-tokenizer.cpp` L106–116](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-tokenizer.cpp#L106-L116 "gnucash/import-export/csv-imp/gnc-tokenizer.cpp L106-L116")

### BUG-077 A missing void reason reactivated a transfer

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/test/gtest-import-backend.cpp#L203-L222 "gnucash/import-export/test/gtest-import-backend.cpp L203-L222")

**Trigger and observed result** — Mark a €75 transfer void but leave its reason empty. It reopened as active.

**Fix and check** — Carry an empty reason separately from an absent void status. It reopened at zero and Unvoid restored €75.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L705–708](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L705-L708 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L705-L708") · [`import-backend.cpp` L909–914](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/import-backend.cpp#L909-L914 "gnucash/import-export/import-backend.cpp L909-L914")

### BUG-078 An explicit currency symbol was ignored

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L128-L154 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L128-L154")

**Trigger and observed result** — Supply £40 for a euro account. It posted as €40.

**Fix and check** — Check the symbol against the selected commodity. The mismatch was rejected and €40 passed.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L876–891](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L876-L891 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L876-L891") · [`gnc-imp-props-price.cpp` L347–352](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-price.cpp#L347-L352 "gnucash/import-export/csv-imp/gnc-imp-props-price.cpp L347-L352")

### BUG-079 Blank amount columns became a zero posting

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L128-L154 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L128-L154")

**Trigger and observed result** — Leave the mapped amount columns empty. A zero-value transaction appeared.

**Fix and check** — Distinguish blank cells from an explicit zero. The blank was rejected and an explicit €0 survived.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L865–873](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L865-L873 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L865-L873")

### BUG-080 A sub-cent split was rounded to zero

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L128-L154 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L128-L154")

**Trigger and observed result** — Supply an amount smaller than one cent in a cent-precision euro account. Import posted zero.

**Fix and check** — Check exact representability. The invalid row was rejected and €0.01 passed.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L894–907](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L894-L907 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L894-L907")

### BUG-081 An undated parent transaction disappeared

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L116-L127 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L116-L127")

**Trigger and observed result** — Omit the date on a standalone €75 transaction. The transfer disappeared from the import.

**Fix and check** — Flag the missing parent date. A continuation row could still inherit its transaction date.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L399–406](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L399-L406 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L399-L406") · [`gnc-import-tx.cpp` L591–606](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-import-tx.cpp#L591-L606 "gnucash/import-export/csv-imp/gnc-import-tx.cpp L591-L606")

### BUG-082 A mapped transfer amount was overwritten

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L155-L183 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L155-L183")

**Trigger and observed result** — Map the destination account in the CSV and supply +€75 and −€65. The offset became −€75.

**Fix and check** — Check the supplied transfer against the transaction value. The conflicting row was rejected before posting.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L910–925](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L910-L925 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L910-L925")

### BUG-085 A same-currency split discarded its amount

**High** · Files differ

**Trigger and observed result** — Supply Amount €75 and Value €65 for a euro split in a euro transaction. Both fields reopened at €65.

**Fix and check** — Reject contradictory same-currency fields. The €40/€40 control imported correctly.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`gnc-imp-props-tx.cpp` L915–924](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L915-L924 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L915-L924")

### BUG-086 Choosing a destination later replaced the transfer amount

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/test/gtest-import-backend.cpp#L238-L270 "gnucash/import-export/test/gtest-import-backend.cpp L238-L270")

**Trigger and observed result** — Supply +€75 and −65, then select a euro destination in the matcher. The offset became −€75 despite the explicit −65.

**Fix and check** — Block Apply for this currency conflict. Selecting a USD destination instead preserved −&#36;65 with a value of −€75. Compare [BUG-082](#bug-082-a-mapped-transfer-amount-was-overwritten).

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`import-backend.cpp` L317–329](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/import-backend.cpp#L317-L329 "gnucash/import-export/import-backend.cpp L317-L329") · [`import-main-matcher.cpp` L2023–2036](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/import-main-matcher.cpp#L2023-L2036 "gnucash/import-export/import-main-matcher.cpp L2023-L2036")

### BUG-088 A third currency changed the booked value

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp#L186-L225 "gnucash/import-export/csv-imp/test/gtest-gnc-imp-props-tx.cpp L186-L225")

**Trigger and observed result** — Import &#36;120 against −£100 with the transaction in euros and a price of €1.10 per dollar. The importer used €100 as the value.

**Fix and check** — Use the price for its intended currency pair. Both account-selection paths preserved &#36;120, −£100 and €132.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`gnc-imp-props-tx.cpp` L745–756](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L745-L756 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L745-L756") · [`gnc-imp-props-tx.cpp` L789–802](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L789-L802 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L789-L802")

### BUG-089 Incorrect decoding silently removed a currency symbol

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/test-tokenizer.cpp#L129-L154 "gnucash/import-export/csv-imp/test/test-tokenizer.cpp L129-L154")

**Trigger and observed result** — Read a Latin-1 £75 field as UTF-8. The importer dropped the pound sign and accepted €75.

**Fix and check** — Reject invalid byte sequences, including when a saved preset chooses the encoding. The correct encoding retained the symbol.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`gnc-tokenizer.cpp` L108–121](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/csv-imp/gnc-tokenizer.cpp#L108-L121 "gnucash/import-export/csv-imp/gnc-tokenizer.cpp L108-L121")

### BUG-075 A multiline note lost its line break

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-imp/test/test-tokenizer.cpp#L156-L180 "gnucash/import-export/csv-imp/test/test-tokenizer.cpp L156-L180")

**Trigger and observed result** — Put two lines in a properly quoted note. The importer joined them with a space.

**Fix and check** — Preserve embedded newlines. The note reopened on two lines.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-tokenizer-csv.cpp` L72–90](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-tokenizer-csv.cpp#L72-L90 "gnucash/import-export/csv-imp/gnc-tokenizer-csv.cpp L72-L90")

### BUG-083 The matcher replaced reconciliation details

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/test/gtest-import-backend.cpp#L224-L237 "gnucash/import-export/test/gtest-import-backend.cpp L224-L237")

**Trigger and observed result** — Import a reconciled €75 transfer with an explicit date. The first split lost its original state and date.

**Fix and check** — Keep source reconciliation metadata. Both sides reopened reconciled with the original date.

[commit `50fbcea1ca`](https://github.com/reinhardullrich/gnucash/commit/50fbcea1ca86d530edd056cb11983f2048b75c5e) · [`gnc-imp-props-tx.cpp` L701–708](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp#L701-L708 "gnucash/import-export/csv-imp/gnc-imp-props-tx.cpp L701-L708") · [`import-backend.cpp` L915–922](https://github.com/reinhardullrich/gnucash/blob/50fbcea1ca86d530edd056cb11983f2048b75c5e/gnucash/import-export/import-backend.cpp#L915-L922 "gnucash/import-export/import-backend.cpp L915-L922")

### BUG-087 Choosing a destination later dropped split details

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/test/gtest-import-backend.cpp#L238-L270 "gnucash/import-export/test/gtest-import-backend.cpp L238-L270")

**Trigger and observed result** — Assign the account in the matcher for a balanced transfer with its own memo and action. The transfer split lost both.

**Fix and check** — Copy the supplied split metadata. Reopening retained `Rent for May`, action `PAY` and the reconciliation date.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`import-backend.cpp` L946–958](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/import-backend.cpp#L946-L958 "gnucash/import-export/import-backend.cpp L946-L958")

[Back to index](#index)

## CSV export

### BUG-009 Exports reported success after a failed final write

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/csv-exp/test/test-csv-export-helpers.cpp#L42-L55 "gnucash/import-export/csv-exp/test/test-csv-export-helpers.cpp L42-L55")

**Trigger and observed result** — Send account and transaction CSV exports to a full device such as `/dev/full`. Both returned success.

**Fix and check** — Check stream state after closing. Both exporters reported failure on the full device.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`csv-transactions-export.cpp` L409–411](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/import-export/csv-exp/csv-transactions-export.cpp#L409-L411 "gnucash/import-export/csv-exp/csv-transactions-export.cpp L409-L411") · [`csv-tree-export.cpp` L98–100](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/import-export/csv-exp/csv-tree-export.cpp#L98-L100 "gnucash/import-export/csv-exp/csv-tree-export.cpp L98-L100")

[Back to index](#index)

## QIF

### BUG-025 Whitespace turned signed amounts into zero

**High** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L227-L233 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L227-L233")

**Trigger and observed result** — Place a space before `12.50` or after `-12.50` in a QIF amount. Both imported as zero.

**Fix and check** — Trim the field before interpreting sign and digits. The reopened entries retained 12.50 and −12.50.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`qif-parse.scm` L429–450](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/gnucash/import-export/qif-imp/qif-parse.scm#L429-L450 "gnucash/import-export/qif-imp/qif-parse.scm L429-L450")

### BUG-031 Percentage allocations zeroed a payment

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L367-L371 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L367-L371")

**Trigger and observed result** — Import 100 with percentage splits of 60% and 40%. The bank and category amounts became zero.

**Fix and check** — Apply each percentage to the declared total. Reopening showed 100 with 60 and 40 allocated.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`qif-objects.scm` L494–504](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/qif-imp/qif-objects.scm#L494-L504 "gnucash/import-export/qif-imp/qif-objects.scm L494-L504")

### BUG-032 Split sum replaced the stated bank amount

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L367-L374 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L367-L374")

**Trigger and observed result** — Put a total of 100 before splits of 60 and 30. GnuCash silently posted 90.

**Fix and check** — Require the allocations to equal the total. The inconsistent record failed and 60 plus 40 passed.

[commit `49234b9449`](https://github.com/reinhardullrich/gnucash/commit/49234b9449f933da4300e31b865192e15af6aee0) · [`qif-objects.scm` L490–505](https://github.com/reinhardullrich/gnucash/blob/49234b9449f933da4300e31b865192e15af6aee0/gnucash/import-export/qif-imp/qif-objects.scm#L490-L505 "gnucash/import-export/qif-imp/qif-objects.scm L490-L505")

### BUG-042 A trailing total bypassed split validation

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L393-L394 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L393-L394")

**Trigger and observed result** — Put `T100.00` after splits of 60 and 30. The same discrepancy as [BUG-032](#bug-032-split-sum-replaced-the-stated-bank-amount) passed when the field order changed.

**Fix and check** — Retain the declared total regardless of position. The mismatch was rejected and 60 plus 40 passed.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`qif-file.scm` L139–146](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/qif-imp/qif-file.scm#L139-L146 "gnucash/import-export/qif-imp/qif-file.scm L139-L146") · [`qif-file.scm` L270–280](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/qif-imp/qif-file.scm#L270-L280 "gnucash/import-export/qif-imp/qif-file.scm L270-L280")

### BUG-043 A truncated amount marker became zero

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L395-L397 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L395-L397")

**Trigger and observed result** — Import `T...` without a complete amount. The transaction reopened at zero.

**Fix and check** — Require a complete amount. The truncated record failed and adding `U1234.56` preserved 1,234.56.

[commit `191e96a310`](https://github.com/reinhardullrich/gnucash/commit/191e96a31039f895a1e9758556f48a0e358b72f2) · [`qif-file.scm` L58–62](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/qif-imp/qif-file.scm#L58-L62 "gnucash/import-export/qif-imp/qif-file.scm L58-L62") · [`qif-file.scm` L139–146](https://github.com/reinhardullrich/gnucash/blob/191e96a31039f895a1e9758556f48a0e358b72f2/gnucash/import-export/qif-imp/qif-file.scm#L139-L146 "gnucash/import-export/qif-imp/qif-file.scm L139-L146")

### BUG-049 A purchase with quantity and price cost zero

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L425-L434 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L425-L434")

**Trigger and observed result** — Import a Buy of four shares at €25 with no explicit total. The shares appeared but both stock value and cash movement were zero.

**Fix and check** — Derive the missing total from price, shares and commission. The purchase reopened with €100 of stock and a €100 cash debit.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-objects.scm` L494–507](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-objects.scm#L494-L507 "gnucash/import-export/qif-imp/qif-objects.scm L494-L507")

### BUG-051 An unfinished file lost the final transaction

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L398-L402 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L398-L402")

**Trigger and observed result** — Omit the last `^` from a file ending in a €75 payment. The import appeared successful without the payment.

**Fix and check** — Reject the incomplete input. Restoring the terminator preserved the €75 payment.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-file.scm` L167–175](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-file.scm#L167-L175 "gnucash/import-export/qif-imp/qif-file.scm L167-L175")

### BUG-055 A stock split ignored existing holdings

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L153-L170 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L153-L170")

**Trigger and observed result** — Save four shares, then import a two-for-one split separately. The holding stayed at four.

**Fix and check** — Include the balance on the split date and surviving imports. The holding became eight even after pruning a duplicate purchase. Later trades had no effect.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-to-gnc.scm` L291–317](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-to-gnc.scm#L291-L317 "gnucash/import-export/qif-imp/qif-to-gnc.scm L291-L317")

### BUG-056 Two payments merged at a missing separator

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L406-L407 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L406-L407")

**Trigger and observed result** — Remove the separator between dated payments of €100 and €75. One €100 payment inherited the second payee, memo and category.

**Fix and check** — Reject a new date before the previous record ends. Restoring the separator kept both payments.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-file.scm` L270–277](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-file.scm#L270-L277 "gnucash/import-export/qif-imp/qif-file.scm L270-L277")

### BUG-057 A purchase debited cash without a share quantity

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L421-L422 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L421-L422")

**Trigger and observed result** — Omit the quantity on a €100 Buy at €25 per share. The cash debit posted with zero shares.

**Fix and check** — Require a nonzero quantity for the affected actions. The incomplete record stopped before posting.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-file.scm` L983–994](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-file.scm#L983-L994 "gnucash/import-export/qif-imp/qif-file.scm L983-L994")

### BUG-058 A share transfer lost its stated value

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L423-L424 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L423-L424")

**Trigger and observed result** — Import four incoming shares priced at €25 with no total. The shares arrived at zero value.

**Fix and check** — Derive the transfer value from the supplied price and quantity. Four shares reopened at €100.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-objects.scm` L494–507](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-objects.scm#L494-L507 "gnucash/import-export/qif-imp/qif-objects.scm L494-L507")

### BUG-061 A sub-cent bank payment became zero

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L177-L179 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L177-L179")

**Trigger and observed result** — Import a €0.004 payment into a euro account with cent precision. The reopened amount was zero.

**Fix and check** — Check currency precision before conversion. The unrepresentable payment was rejected.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-to-gnc.scm` L352–364](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-to-gnc.scm#L352-L364 "gnucash/import-export/qif-imp/qif-to-gnc.scm L352-L364")

### BUG-063 Leading punctuation changed a security symbol

**High** · Files differ

**Trigger and observed result** — Import a €71 quote for `.EX` alongside a different security named `EX`. The quote reached the wrong security.

**Fix and check** — Decode quoted symbols without dropping punctuation. Both `.EX` and `^EX` retained their exact symbols.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-file.scm` L1270–1288](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-file.scm#L1270-L1288 "gnucash/import-export/qif-imp/qif-file.scm L1270-L1288")

### BUG-064 Impossible transaction dates fell back to the import date

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L183-L188 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L183-L188")

**Trigger and observed result** — Give a €120 payment a date of 31 February. It posted on the import date.

**Fix and check** — Reject invalid calendar dates. The invalid payment was absent and the 28 February control kept its stated date.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-parse.scm` L270–279](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-parse.scm#L270-L279 "gnucash/import-export/qif-imp/qif-parse.scm L270-L279") · [`qif-parse.scm` L376–382](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-parse.scm#L376-L382 "gnucash/import-export/qif-imp/qif-parse.scm L376-L382")

### BUG-066 Share precision rounded a purchase to zero shares

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L171-L174 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L171-L174")

**Trigger and observed result** — Buy 0.00001 shares for €1 in an account with four decimal places. Cash fell by €1 but holdings did not increase.

**Fix and check** — Check the mapped account’s precision before posting. The smaller purchase was rejected and 0.0001 shares passed.

[commit `e51988c72d`](https://github.com/reinhardullrich/gnucash/commit/e51988c72daa9df58ea29acc589502a81a2171f4) · [`qif-to-gnc.scm` L466–480](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-to-gnc.scm#L466-L480 "gnucash/import-export/qif-imp/qif-to-gnc.scm L466-L480")

### BUG-067 Dividend commission caused an imbalance

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L175-L177 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L175-L177")

**Trigger and observed result** — Import a net dividend of €98 with a €2 fee. The importer created a −€2 Imbalance-EUR entry.

**Fix and check** — Reconstruct gross income and net cash. The recovered amounts were €100 income, €98 cash and €2 fees.

[commit `e51988c72d`](https://github.com/reinhardullrich/gnucash/commit/e51988c72daa9df58ea29acc589502a81a2171f4) · [`qif-to-gnc.scm` L885–896](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-to-gnc.scm#L885-L896 "gnucash/import-export/qif-imp/qif-to-gnc.scm L885-L896")

### BUG-068 The first expense was treated as opening equity

**High** · Files differ

**Trigger and observed result** — Use a bank account and mapped expense category both named Bank. The first of two €12 fees went to retained earnings.

**Fix and check** — Require an account transfer for this opening-balance shortcut. Both fees used the mapped expense category.

[commit `e51988c72d`](https://github.com/reinhardullrich/gnucash/commit/e51988c72daa9df58ea29acc589502a81a2171f4) · [`qif-file.scm` L624–635](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-file.scm#L624-L635 "gnucash/import-export/qif-imp/qif-file.scm L624-L635")

### BUG-069 A negative stock split inverted the position

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L410 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L410")

**Trigger and observed result** — Supply a negative split ratio on four shares. Holdings became −8.

**Fix and check** — Require a positive ratio. The negative ratio failed and a valid one-for-two reverse split left two shares.

[commit `e51988c72d`](https://github.com/reinhardullrich/gnucash/commit/e51988c72daa9df58ea29acc589502a81a2171f4) · [`qif-file.scm` L984–990](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-file.scm#L984-L990 "gnucash/import-export/qif-imp/qif-file.scm L984-L990")

### BUG-070 An ambiguous symbol selected the wrong exchange

**High** · Files differ

**Trigger and observed result** — Create EX on two exchanges and import a €71 quote with only the symbol. One exchange received it arbitrarily.

**Fix and check** — Track ambiguous symbols. The importer skipped the unresolved price.

[commit `e51988c72d`](https://github.com/reinhardullrich/gnucash/commit/e51988c72daa9df58ea29acc589502a81a2171f4) · [`qif-to-gnc.scm` L1416–1420](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-to-gnc.scm#L1416-L1420 "gnucash/import-export/qif-imp/qif-to-gnc.scm L1416-L1420") · [`qif-to-gnc.scm` L556–558](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-to-gnc.scm#L556-L558 "gnucash/import-export/qif-imp/qif-to-gnc.scm L556-L558")

### BUG-071 A bank payment without any amount became zero

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L408-L409 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L408-L409")

**Trigger and observed result** — Omit both the transaction total and split amounts. The bank record posted as zero.

**Fix and check** — Require a payment amount. The incomplete payment failed and an explicit €75 payment retained its value.

[commit `e51988c72d`](https://github.com/reinhardullrich/gnucash/commit/e51988c72daa9df58ea29acc589502a81a2171f4) · [`qif-objects.scm` L505–508](https://github.com/reinhardullrich/gnucash/blob/e51988c72daa9df58ea29acc589502a81a2171f4/gnucash/import-export/qif-imp/qif-objects.scm#L505-L508 "gnucash/import-export/qif-imp/qif-objects.scm L505-L508")

### BUG-084 Default category mapping cancelled bank fees

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L148-L150 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L148-L150")

**Trigger and observed result** — Import two €12 fees with an expense category named Bank in an account named Bank. Default mapping posted both sides to that account, giving zero net movement.

**Fix and check** — Keep category and account mappings distinct. Reopening showed a €24 bank outflow and €24 expense. [BUG-068](#bug-068-the-first-expense-was-treated-as-opening-equity) covers the separate opening-balance shortcut.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`qif-dialog-utils.scm` L460–484](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/qif-imp/qif-dialog-utils.scm#L460-L484 "gnucash/import-export/qif-imp/qif-dialog-utils.scm L460-L484") · [`qif-to-gnc.scm` L367–374](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/qif-imp/qif-to-gnc.scm#L367-L374 "gnucash/import-export/qif-imp/qif-to-gnc.scm L367-L374")

### BUG-090 An unrepresentable reverse split silently did nothing

**High** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L151-L154 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L151-L154")

**Trigger and observed result** — Apply a one-for-two split to 0.0001 shares at four-decimal precision. The transaction posted with unchanged holdings.

**Fix and check** — Reject 0.00005 shares, including after duplicate removal. A control position of 0.0002 became 0.0001.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`qif-to-gnc.scm` L313–330](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/qif-imp/qif-to-gnc.scm#L313-L330 "gnucash/import-export/qif-imp/qif-to-gnc.scm L313-L330") · [`qif-merge-groups.scm` L195–203](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/qif-imp/qif-merge-groups.scm#L195-L203 "gnucash/import-export/qif-imp/qif-merge-groups.scm L195-L203")

### BUG-093 A Buy with a negative quantity reduced both cash and shares

**High** · Files differ · Reproduced on stock Fedora 5.17 · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L411-L412 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L411-L412")

**Trigger and observed result** — Import a €100 Buy for −4 shares. Cash decreased by €100 and four shares disappeared.

**Fix and check** — Require a positive quantity. The invalid trade was blocked and the control added four shares for €100.

[commit `7954e7ea3a`](https://github.com/reinhardullrich/gnucash/commit/7954e7ea3a13b1185a862d90138a2f4ce0648735) · [`qif-file.scm` L996–1005](https://github.com/reinhardullrich/gnucash/blob/7954e7ea3a13b1185a862d90138a2f4ce0648735/gnucash/import-export/qif-imp/qif-file.scm#L996-L1005 "gnucash/import-export/qif-imp/qif-file.scm L996-L1005")

### BUG-052 Transaction memo disappeared after the splits

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-parse.scm#L403-L405 "gnucash/import-export/qif-imp/test/test-qif-parse.scm L403-L405")

**Trigger and observed result** — Place the transaction memo after the €60 and €40 allocations. The memo was lost although the amounts survived.

**Fix and check** — Attach the memo to the transaction’s default split. The reference and allocations survived reopening.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-file.scm` L316–321](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-file.scm#L316-L321 "gnucash/import-export/qif-imp/qif-file.scm L316-L321")

### BUG-062 Cancelling conversion left quotes behind

**Medium** · Files differ · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm#L156-L167 "gnucash/import-export/qif-imp/test/test-qif-merge-groups.scm L156-L167")

**Trigger and observed result** — Convert a purchase and a historical price, then cancel. Two price records remained.

**Fix and check** — Defer price recording until Apply. Cancelling preserved the prior €25 quote and discarding a duplicate added no quote.

[commit `36535b7fe9`](https://github.com/reinhardullrich/gnucash/commit/36535b7fe9b1a2f755fabe4ea69defbaa837135d) · [`qif-to-gnc.scm` L548–566](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-to-gnc.scm#L548-L566 "gnucash/import-export/qif-imp/qif-to-gnc.scm L548-L566") · [`qif-merge-groups.scm` L195–199](https://github.com/reinhardullrich/gnucash/blob/36535b7fe9b1a2f755fabe4ea69defbaa837135d/gnucash/import-export/qif-imp/qif-merge-groups.scm#L195-L199 "gnucash/import-export/qif-imp/qif-merge-groups.scm L195-L199")

[Back to index](#index)

## Reports

### BUG-001 Advanced Portfolio printed a partial grand total

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/report/reports/standard/test/test-portfolios.scm#L810-L816 "gnucash/report/reports/standard/test/test-portfolios.scm L810-L816")

**Trigger and observed result** — Render one normal holding followed by a holding whose average cost calculation divides by zero. The first holding alone became the portfolio total.

**Fix and check** — The report retains the completed row, displays the error and omits the grand total. The normal portfolio still totals correctly.

[commit `e9deacf0ec`](https://github.com/reinhardullrich/gnucash/commit/e9deacf0ec2179081fdca6864d8e114a7d82796a) · [`advanced-portfolio.scm` L1076–1089](https://github.com/reinhardullrich/gnucash/blob/e9deacf0ec2179081fdca6864d8e114a7d82796a/gnucash/report/reports/standard/advanced-portfolio.scm#L1076-L1089 "gnucash/report/reports/standard/advanced-portfolio.scm L1076-L1089") · [`advanced-portfolio.scm` L1152–1158](https://github.com/reinhardullrich/gnucash/blob/e9deacf0ec2179081fdca6864d8e114a7d82796a/gnucash/report/reports/standard/advanced-portfolio.scm#L1152-L1158 "gnucash/report/reports/standard/advanced-portfolio.scm L1152-L1158")

### BUG-010 Average Balance counted the wrong number of days

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/report/reports/standard/test/test-average-balance.scm#L84-L92 "gnucash/report/reports/standard/test/test-average-balance.scm L84-L92")

**Trigger and observed result** — Run the April 1979 example under Asia/Nicosia. Its daily average was &#36;148.28 instead of &#36;150.00.

**Fix and check** — Iterate calendar dates and use each closing balance. All seven tested time zones returned &#36;150.00.

[commit `ab4aa77c14`](https://github.com/reinhardullrich/gnucash/commit/ab4aa77c14fdfede7d1589b1ddda346ca652927a) · [`average-balance.scm` L145–155](https://github.com/reinhardullrich/gnucash/blob/ab4aa77c14fdfede7d1589b1ddda346ca652927a/gnucash/report/reports/example/average-balance.scm#L145-L155 "gnucash/report/reports/example/average-balance.scm L145-L155")

[Back to index](#index)

## Desktop

### BUG-028 Closing a report tab crashed the GUI

**High** · Files match · Crash dumps from stock Fedora 5.17 · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/gnome/test/test-close-report-tab.scm#L20-L45 "gnucash/gnome/test/test-close-report-tab.scm L20-L45")

**Trigger and observed result** — Close a report while its focus callback is queued or while rendering runs. Four desktop crash dumps showed the same action lookup during report focus.

**Fix and check** — Check the page and window again after rendering. The GUI test closed tabs at both points and exited normally. The original click sequence is unknown.

[commit `cc5592cd42`](https://github.com/reinhardullrich/gnucash/commit/cc5592cd428b4adf5eee480145a7b0e0942101e1) · [`gnc-plugin-page-report.cpp` L333–345](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/gnucash/gnome/gnc-plugin-page-report.cpp#L333-L345 "gnucash/gnome/gnc-plugin-page-report.cpp L333-L345") · [`gnc-plugin-page-report.cpp` L452–466](https://github.com/reinhardullrich/gnucash/blob/cc5592cd428b4adf5eee480145a7b0e0942101e1/gnucash/gnome/gnc-plugin-page-report.cpp#L452-L466 "gnucash/gnome/gnc-plugin-page-report.cpp L452-L466")

### BUG-096 New Lot modified a read-only book in memory

**Medium** · Files match

**Trigger and observed result** — Open Lots in a read-only SQLite book and choose New Lot. A lot appeared, the book became dirty and save errors followed.

**Fix and check** — Disable editing controls and guard command dispatch. A direct New Lot request left the book clean and the file byte-identical.

[commit `d5307c2e63`](https://github.com/reinhardullrich/gnucash/commit/d5307c2e6323b9378c42bba9b0e6cb1a09fc4e3b) · [`dialog-lot-viewer.c` L786–794](https://github.com/reinhardullrich/gnucash/blob/d5307c2e6323b9378c42bba9b0e6cb1a09fc4e3b/gnucash/gnome/dialog-lot-viewer.c#L786-L794 "gnucash/gnome/dialog-lot-viewer.c L786-L794") · [`dialog-lot-viewer.c` L1124–1129](https://github.com/reinhardullrich/gnucash/blob/d5307c2e6323b9378c42bba9b0e6cb1a09fc4e3b/gnucash/gnome/dialog-lot-viewer.c#L1124-L1129 "gnucash/gnome/dialog-lot-viewer.c L1124-L1129")

### BUG-121 Preferences controls were unreachable on a short screen

**Medium** · Files match

**Trigger and observed result** — Load all 14 Preferences pages on a display 740 pixels high. The dialog required 804 pixels and lower controls were out of reach.

**Fix and check** — Put the notebook in a scrolling container. The final controls became reachable at 740 pixels.

[commit `087671531e`](https://github.com/reinhardullrich/gnucash/commit/087671531e4ed9ffcd910cdc5cf96bb2139fa59b) · [`dialog-preferences.c` L1473–1483](https://github.com/reinhardullrich/gnucash/blob/087671531e4ed9ffcd910cdc5cf96bb2139fa59b/gnucash/gnome-utils/dialog-preferences.c#L1473-L1483 "gnucash/gnome-utils/dialog-preferences.c L1473-L1483")

### BUG-122 A closed register retained a stale accessibility parent

**Medium** · Files match · [Related test](https://github.com/reinhardullrich/gnucash/blob/68d2b01052826971b128da7e846a4f55e2c5da60/gnucash/gnome/test/test-close-register-tab.scm#L20-L45 "gnucash/gnome/test/test-close-register-tab.scm L20-L45")

**Trigger and observed result** — Retain the register and its accessible object, then close the tab. The old widget remained attached. An accessibility crash dump involved this lookup.

**Fix and check** — Chain disposal to the GTK parent class. The regression verified detachment and a separate accessibility client queried the cache through 12 closes. The original crash sequence remains uncertain.

[commit `bf99e1af11`](https://github.com/reinhardullrich/gnucash/commit/bf99e1af113865381b2fcce1a8dcccd1a1fba15b) · [`gnc-split-reg.c` L500–515](https://github.com/reinhardullrich/gnucash/blob/bf99e1af113865381b2fcce1a8dcccd1a1fba15b/gnucash/gnome/gnc-split-reg.c#L500-L515 "gnucash/gnome/gnc-split-reg.c L500-L515")

[Back to index](#index)

## Excluded from the bug count

The original case numbers are retained so the three omissions can be reconciled with the audit.

- **003 · Match bars on Fedora.** GdkPixbuf also rejected a valid one-pixel XPM outside GnuCash. Drawing the bars directly works around a platform dependency.
- **094 · Missing QIF dividend amount.** The fork distinguishes an absent amount from an explicit zero. This adds an input requirement where the source supplied no value to recover.
- **120 · Unpriced portfolio holdings.** An upstream test explicitly expected a one-unit fallback. Withholding that valuation changes a tested reporting convention.

[Back to index](#index)
