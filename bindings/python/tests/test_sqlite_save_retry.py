"""Regression tests for SQLite returning SQLITE_BUSY at the final COMMIT."""
from contextlib import closing
from pathlib import Path
import sqlite3
import tempfile
import unittest

from gnucash import Account, GncNumeric, Session, SessionOpenMode, Split, Transaction
from gnucash import gnucash_core_c as core
from gnucash.gnucash_core import GnuCashBackendException


class TestSQLiteSaveRetry(unittest.TestCase):
    def exercise_retry(self, operation):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "book.gnucash"
            uri = "sqlite3://" + path.as_posix()
            try:
                session = Session(uri, SessionOpenMode.SESSION_NEW_STORE)
            except GnuCashBackendException as exc:
                if core.ERR_BACKEND_NO_HANDLER in exc.errors:
                    self.skipTest("SQLite backend unavailable")
                raise
            with session:
                book = session.book
                account = Account(book)
                account.SetName("Bank")
                account.SetType(core.ACCT_TYPE_BANK)
                account.SetCommodity(book.get_table().lookup("CURRENCY", "EUR"))
                book.get_root_account().append_child(account)
                account.SetDescription("original")
                if operation == "transaction":
                    transaction = Transaction(book)
                    transaction.BeginEdit()
                    transaction.SetCurrency(account.GetCommodity())
                    transaction.SetDescription("original transaction")
                    for amount in (10, -10):
                        split = Split(book)
                        split.SetParent(transaction)
                        split.SetAccount(account)
                        split.SetValue(GncNumeric(amount))
                        split.SetAmount(GncNumeric(amount))
                    transaction.CommitEdit()

            with closing(sqlite3.connect(path, isolation_level=None)) as reader:
                query = "SELECT description FROM accounts WHERE name='Bank'"
                with Session(uri) as session:
                    book = session.book
                    account = book.get_root_account().lookup_by_name("Bank")
                    reader.execute("BEGIN")
                    self.assertEqual(reader.execute(query).fetchone(), ("original",))
                    if operation == "transaction":
                        transaction = account.GetSplitList()[0].GetParent()
                        transaction.BeginEdit()
                        transaction.SetDescription("edited transaction")
                        transaction.CommitEdit()
                        self.assertEqual(transaction.GetDescription(), "edited transaction")
                        self.assertFalse(transaction.IsOpen())
                    elif operation == "rewrite":
                        session.safe_save(None)
                    else:
                        account.SetDescription("first edit")
                        self.assertEqual(account.GetDescription(), "first edit")
                    self.assertTrue(core.qof_book_session_not_saved(book.instance))
                    self.assertEqual(session.get_error(), core.ERR_SQL_COMMIT_PENDING)

                    # Another edit must join the pending transaction.
                    account.SetDescription("latest edit")
                    with self.assertRaises(GnuCashBackendException) as failed_retry:
                        session.save()
                    self.assertIn(core.ERR_SQL_COMMIT_PENDING, failed_retry.exception.errors)
                    self.assertTrue(core.qof_book_session_not_saved(book.instance))
                    self.assertEqual(reader.execute(query).fetchone(), ("original",))
                    reader.execute("ROLLBACK")

                    session.save()
                    self.assertFalse(core.qof_book_session_not_saved(book.instance))
                    self.assertEqual(reader.execute(query).fetchone(), ("latest edit",))
                self.assertEqual(reader.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))
                self.assertEqual(reader.execute("PRAGMA integrity_check").fetchone(), ("ok",))
                self.assertIsNone(reader.execute(
                    "SELECT name FROM sqlite_master WHERE name GLOB '*_back'").fetchone())
                with Session(uri) as reopened:
                    account = reopened.book.get_root_account().lookup_by_name("Bank")
                    self.assertEqual(account.GetDescription(), "latest edit")
                    if operation == "transaction":
                        transaction = account.GetSplitList()[0].GetParent()
                        self.assertEqual(transaction.GetDescription(), "edited transaction")
                        self.assertEqual(transaction.CountSplits(), 2)
                self.assertEqual(reader.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def test_account_edit(self):
        self.exercise_retry("account")

    def test_full_rewrite(self):
        self.exercise_retry("rewrite")

    def test_transaction_edit(self):
        self.exercise_retry("transaction")


if __name__ == "__main__":
    unittest.main()
