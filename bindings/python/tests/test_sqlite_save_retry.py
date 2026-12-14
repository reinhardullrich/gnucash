"""SQLite save, retry, and lock cleanup regressions."""
from contextlib import closing, contextmanager
import ctypes
from ctypes.util import find_library
from datetime import date, datetime, timedelta, timezone
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile
import unittest

from gnucash import Account, GncNumeric, GncPrice, Session, SessionOpenMode, Split, Transaction
from gnucash import gnucash_core_c as core
from gnucash.gnucash_core import GnuCashBackendException


class TestSQLiteSaveRetry(unittest.TestCase):
    def test_price_only_new_book(self):
        # Do not request a root account before saving, even indirectly.
        with tempfile.TemporaryDirectory() as directory:
            uri = "sqlite3://" + str(Path(directory) / "prices.gnucash")
            offset = timezone(timedelta(hours=5, minutes=30))
            times = [datetime(2026, 1, 15, 0, 30, tzinfo=timezone.utc),
                     datetime(2026, 7, 15, 0, 30, tzinfo=offset),
                     date(2026, 8, 1), datetime(2026, 9, 1, 14), 1780401600]
            with Session(uri, SessionOpenMode.SESSION_NEW_STORE) as session:
                book = session.book
                table = book.get_table()
                for when in times:
                    price = GncPrice(book)
                    price.set_commodity(table.lookup("CURRENCY", "USD"))
                    price.set_currency(table.lookup("CURRENCY", "EUR"))
                    price.set_time64(when)
                    price.set_value(GncNumeric(9, 10))
                    self.assertTrue(book.get_price_db().add_price(price))
                session.save()
            with Session(uri, SessionOpenMode.SESSION_READ_ONLY) as session:
                book = session.book
                table = book.get_table()
                quotes = book.get_price_db().get_prices(
                    table.lookup("CURRENCY", "USD"), table.lookup("CURRENCY", "EUR"))
                self.assertCountEqual([q.get_time64() for q in quotes],
                                      [datetime.fromtimestamp(t.timestamp()) for t in times[:2]]
                                      + [datetime(2026, 8, 1), times[3], datetime.fromtimestamp(times[4])])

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

    @contextmanager
    def saved_book(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "book.gnucash"
            uri = "sqlite3://" + str(path)
            with Session(uri, SessionOpenMode.SESSION_NEW_STORE) as session:
                for name in ("A", "B"):
                    account = Account(session.book)
                    account.SetName(name)
                    account.SetDescription("original")
                    account.SetType(core.ACCT_TYPE_BANK)
                    account.SetCommodity(session.book.get_table().lookup("CURRENCY", "EUR"))
                    session.book.get_root_account().append_child(account)
            yield path, uri

    def test_inverse_quote_is_never_saved(self):
        with self.saved_book() as (path, uri):
            with Session(uri) as session:
                book = session.book
                table = book.get_table()
                price = GncPrice(book)
                price.begin_edit()
                price.set_commodity(table.lookup("CURRENCY", "USD"))
                price.set_currency(table.lookup("CURRENCY", "EUR"))
                price.set_time64(datetime(2026, 1, 15, 12))
                price.set_value(GncNumeric(9, 10))
                price.commit_edit()
                self.assertTrue(book.get_price_db().add_price(price))
                price.unref()
            for mode in (SessionOpenMode.SESSION_NORMAL_OPEN, SessionOpenMode.SESSION_READ_ONLY):
                with Session(uri, mode) as session:
                    book = session.book
                    table = book.get_table()
                    price = book.get_price_db().lookup_latest(
                        table.lookup("CURRENCY", "USD"), table.lookup("CURRENCY", "EUR"))
                    self.assertFalse(core.qof_book_session_not_saved(book.instance))
                    inverse = core.gnc_price_invert(price.instance)
                    try:
                        self.assertEqual(core.gnc_price_get_source(inverse), core.PRICE_SOURCE_TEMP)
                        self.assertEqual(core.gnc_price_get_value(inverse).num, 10)
                        self.assertEqual(core.gnc_price_get_value(inverse).denom, 9)
                    finally:
                        core.gnc_price_unref(inverse)
                    self.assertFalse(core.qof_book_session_not_saved(book.instance))
                    self.assertEqual(session.get_error(), core.ERR_BACKEND_NO_ERR)
                    self.assertEqual(book.get_price_db().get_num_prices(), 1)
                with closing(sqlite3.connect(path)) as db:
                    self.assertEqual(db.execute("SELECT COUNT(*) FROM prices").fetchone(), (1,))
                    self.assertEqual(db.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def test_interrupted_recovery_is_atomic_and_readonly(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as db:
            ddl = db.execute("SELECT sql FROM sqlite_master WHERE name='accounts'").fetchone()[0]
            db.execute("ALTER TABLE accounts RENAME TO accounts_back")
            db.execute(ddl)
            db.execute("INSERT INTO accounts SELECT * FROM accounts_back")
            db.execute("UPDATE accounts SET description='later edit' WHERE name='A'")
            db.commit()
            def rows(table):
                return db.execute(f"SELECT * FROM {table} ORDER BY guid").fetchall()
            previous = (rows("accounts"), rows("accounts_back"))
            original = path.read_bytes()
            with self.assertRaises(GnuCashBackendException):
                Session(uri, SessionOpenMode.SESSION_READ_ONLY)
            self.assertEqual(path.read_bytes(), original)
            with self.assertRaises(GnuCashBackendException):
                Session(uri)
            self.assertEqual(previous, (rows("accounts"), rows("accounts_back")))
            self.assertEqual(db.execute("SELECT count(*) FROM gnclock").fetchone(), (0,))
            self.assertIsNone(db.execute("SELECT name FROM sqlite_master WHERE name='accounts_merge'").fetchone())
            # Identical copies can safely be recovered on a writable open.
            db.execute("UPDATE accounts_back SET description='later edit' WHERE name='A'")
            db.commit()
            with Session(uri) as recovered:
                self.assertEqual(recovered.book.get_root_account().lookup_by_name("A").GetDescription(), "later edit")
            self.assertEqual(rows("accounts"), previous[0])
            self.assertIsNone(db.execute("SELECT name FROM sqlite_master WHERE name='accounts_back'").fetchone())
            original = path.read_bytes()
            read = Session(uri, SessionOpenMode.SESSION_READ_ONLY)
            self.assertEqual(read.book.get_root_account().lookup_by_name("A").GetDescription(), "later edit")
            read.end()
            read.destroy()
            self.assertEqual(path.read_bytes(), original)

    def test_readonly_does_not_create_missing_schema(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as db:
            db.execute("DROP TABLE versions")
            db.commit()
            original = path.read_bytes()
            with self.assertRaises(GnuCashBackendException) as failed:
                Session(uri, SessionOpenMode.SESSION_READ_ONLY)
            self.assertIn(core.ERR_SQL_MISSING_DATA, failed.exception.errors)
            self.assertEqual(path.read_bytes(), original)

    def test_readonly_wal_snapshot_releases_reader_after_loading(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path, timeout=0)) as writer:
            self.assertEqual(writer.execute("PRAGMA journal_mode=WAL").fetchone(), ("wal",))
            writer.execute("UPDATE accounts SET code='in WAL' WHERE name='A'")
            writer.commit()
            wal = Path(str(path) + "-wal")
            before = path.read_bytes(), wal.read_bytes()
            read = Session()
            read.begin(uri, SessionOpenMode.SESSION_READ_ONLY)
            self.assertEqual((path.read_bytes(), wal.read_bytes()), before)
            writer.execute("UPDATE accounts SET code='during load' WHERE name='A'")
            writer.commit()
            before = path.read_bytes(), wal.read_bytes()
            read.load()
            account = read.book.get_root_account().lookup_by_name("A")
            self.assertEqual(account.GetCode(), "in WAL")
            self.assertEqual((path.read_bytes(), wal.read_bytes()), before)
            # A fully loaded read-only book must not hold up the actual writer.
            self.assertEqual(writer.execute("PRAGMA wal_checkpoint(TRUNCATE)").fetchone()[0], 0)
            writer.execute("UPDATE accounts SET code='next edit' WHERE name='A'")
            writer.commit()
            before = path.read_bytes(), wal.read_bytes()
            read.end()
            read.destroy()
            self.assertEqual((path.read_bytes(), wal.read_bytes()), before)

    def test_readonly_does_not_replay_hot_journal(self):
        with self.saved_book() as (path, uri):
            with closing(sqlite3.connect(path)) as db:
                db.execute("CREATE TABLE journal_fixture (value BLOB)")
                db.executemany("INSERT INTO journal_fixture VALUES (zeroblob(4000))",
                               [()] * 30)
                db.commit()
            subprocess.run([sys.executable, "-c", """
import os, sqlite3, sys
db = sqlite3.connect(sys.argv[1])
db.execute("PRAGMA cache_size=2")
db.execute("UPDATE journal_fixture SET value=randomblob(4000)")
os._exit(0)
""", str(path)], check=True)
            journal = Path(str(path) + "-journal")
            before = path.read_bytes(), journal.read_bytes()
            with self.assertRaises(GnuCashBackendException):
                Session(uri, SessionOpenMode.SESSION_READ_ONLY)
            self.assertEqual((path.read_bytes(), journal.read_bytes()), before)

    def test_write_failure_survives_another_edit(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as writer:
            with Session(uri) as session:
                root = session.book.get_root_account()
                writer.execute("BEGIN IMMEDIATE")
                root.lookup_by_name("A").SetDescription("new A")
                self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                with self.assertRaises(GnuCashBackendException):
                    session.save()
                writer.rollback()
                root.lookup_by_name("B").SetDescription("new B")
                self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                session.save()
                self.assertFalse(core.qof_book_session_not_saved(session.book.instance))
            with Session(uri) as reopened:
                for name in ("A", "B"):
                    self.assertEqual(reopened.book.get_root_account().lookup_by_name(name)
                                     .GetDescription(), "new " + name)
            self.assertEqual(writer.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def test_ordinary_edit_respects_external_commit(self):
        with self.saved_book() as (_, uri):
            session = Session(uri)
            account = session.book.get_root_account().lookup_by_name("A")
            subprocess.run([sys.executable, "-c", """
import sys
from gnucash import Session, SessionOpenMode
with Session(sys.argv[1], SessionOpenMode.SESSION_BREAK_LOCK) as writer:
    writer.book.get_root_account().lookup_by_name("A").SetCode("other writer")
""", uri], check=True)
            account.SetDescription("local edit")
            with self.assertRaises(GnuCashBackendException) as failed:
                session.save()
            self.assertIn(core.ERR_BACKEND_MODIFIED, failed.exception.errors)
            self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
            self.assertEqual(account.GetDescription(), "local edit")
            session.end()
            session.destroy()
            with Session(uri) as reopened:
                account = reopened.book.get_root_account().lookup_by_name("A")
                self.assertEqual((account.GetCode(), account.GetDescription()), ("other writer", "original"))

    def test_retry_respects_external_commit(self):
        for next_account in (None, "A", "B"):
            with self.subTest(next_account=next_account), self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as writer:
                session = Session(uri)
                root = session.book.get_root_account()
                writer.execute("BEGIN IMMEDIATE")
                writer.execute("UPDATE accounts SET code='external' WHERE name='A'")
                root.lookup_by_name("A").SetDescription("pending")
                self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                writer.commit()
                if next_account:
                    root.lookup_by_name(next_account).SetDescription("second edit")
                for _ in range(2):
                    with self.assertRaises(GnuCashBackendException) as failed:
                        session.save()
                    self.assertIn(core.ERR_BACKEND_MODIFIED, failed.exception.errors)
                    self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                self.assertEqual(root.lookup_by_name("A").GetDescription(),
                                 "second edit" if next_account == "A" else "pending")
                session.end()
                session.destroy()
                with Session(uri) as reopened:
                    account = reopened.book.get_root_account().lookup_by_name("A")
                    self.assertEqual(account.GetCode(), "external")
                    self.assertEqual(account.GetDescription(), "original")
                self.assertEqual(writer.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def test_blocked_close_can_retry_or_save(self):
        for save in (False, True):
            with self.subTest(save=save), self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as reader:
                session = Session(uri)
                reader.execute("BEGIN")
                reader.execute("SELECT * FROM accounts").fetchall()
                session.book.get_root_account().lookup_by_name("A").SetDescription("pending")
                with self.assertRaises(GnuCashBackendException):
                    session.end()
                self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                reader.rollback()
                if save:
                    session.save()
                session.end()
                session.destroy()
                self.assertEqual(reader.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))
                with Session(uri) as reopened:
                    self.assertEqual(reopened.book.get_root_account().lookup_by_name("A")
                                     .GetDescription(), "pending" if save else "original")

    def test_recovery_keeps_indexes_and_triggers(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as other:
            other.executescript("""
                CREATE TABLE audit_events (code TEXT);
                CREATE VIEW account_summary AS SELECT name, code FROM accounts;
                CREATE VIEW bank_codes AS SELECT code FROM account_summary WHERE name='A';
                CREATE TRIGGER edit_summary INSTEAD OF UPDATE ON account_summary
                    BEGIN UPDATE accounts SET code=NEW.code WHERE name=OLD.name; END;
                CREATE UNIQUE INDEX audit_code_index ON accounts(code) WHERE code <> '';
                CREATE TRIGGER audit_keep AFTER UPDATE OF code ON accounts
                    BEGIN INSERT INTO audit_events VALUES (NEW.code); END;
            """)
            schema = "SELECT name, sql FROM sqlite_master WHERE type IN ('index', 'trigger', 'view') ORDER BY name"
            original = other.execute(schema).fetchall()
            with Session(uri) as session:
                other.execute("BEGIN")
                other.execute("SELECT * FROM accounts").fetchall()
                session.book.get_root_account().lookup_by_name("A").SetDescription("pending")
                with self.assertRaises(GnuCashBackendException):
                    session.end()
                other.rollback()
                session.save()
                self.assertFalse(core.qof_book_session_not_saved(session.book.instance))
            self.assertEqual(other.execute(schema).fetchall(), original)
            with Session(uri) as reopened:
                account = reopened.book.get_root_account().lookup_by_name("A")
                self.assertEqual(account.GetDescription(), "pending")
                account.SetCode("verified")
            self.assertEqual(other.execute("SELECT code FROM audit_events").fetchall(), [("verified",)])
            self.assertEqual(other.execute("""
                SELECT name FROM accounts INDEXED BY audit_code_index
                WHERE code <> '' AND code = 'verified'""").fetchall(), [("A",)])
            self.assertEqual(other.execute("SELECT * FROM bank_codes").fetchall(), [("verified",)])
            with self.assertRaises(sqlite3.IntegrityError):
                other.execute("UPDATE accounts SET code='verified' WHERE name='B'")
            other.rollback()
            self.assertEqual(other.execute("PRAGMA integrity_check").fetchone(), ("ok",))
            self.assertEqual(other.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def test_rejected_index_restore_rolls_back_whole_save(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as other:
            other.executescript("""
                UPDATE accounts SET code='taken' WHERE name='B';
                CREATE UNIQUE INDEX "book code" ON accounts(code) WHERE code <> '';
            """)
            with Session(uri) as session:
                account = session.book.get_root_account().lookup_by_name("A")
                other.execute("BEGIN")
                other.execute("SELECT * FROM accounts").fetchall()
                account.SetDescription("pending")
                with self.assertRaises(GnuCashBackendException):
                    session.end()
                other.rollback()
                account.SetCode("taken")
                with self.assertRaises(GnuCashBackendException):
                    session.save()
                self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                self.assertEqual(other.execute("SELECT description FROM accounts WHERE name='A'")
                                 .fetchone(), ("original",))
                self.assertEqual(other.execute(
                    """SELECT name FROM accounts INDEXED BY "book code" WHERE code <> ''""")
                    .fetchall(), [("B",)])
                account.SetCode("available")
                session.save()
            with Session(uri) as reopened:
                account = reopened.book.get_root_account().lookup_by_name("A")
                self.assertEqual((account.GetCode(), account.GetDescription()), ("available", "pending"))
            self.assertEqual(other.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def add_transaction(self, book):
        transaction = Transaction(book)
        transaction.BeginEdit()
        transaction.SetCurrency(book.get_table().lookup("CURRENCY", "EUR"))
        transaction.SetDescription("before")
        for name, amount in (("A", 10), ("B", -10)):
            split = Split(book)
            split.SetParent(transaction)
            split.SetAccount(book.get_root_account().lookup_by_name(name))
            split.SetAmount(GncNumeric(amount))
            split.SetValue(GncNumeric(amount))
        transaction.CommitEdit()
        return transaction

    def test_empty_lot_survives_reopen(self):
        with self.saved_book() as (_, uri):
            with Session(uri) as session:
                account = session.book.get_root_account().lookup_by_name("A")
                lot = core.gnc_lot_make_default(account.instance)
                core.xaccAccountInsertLot(account.instance, lot)
            with Session(uri) as reopened:
                account = reopened.book.get_root_account().lookup_by_name("A")
                lots = account.GetLotList()
                self.assertEqual(len(lots), 1)
                self.assertEqual(lots[0].count_splits(), 0)

    def test_reversal_link_survives_reopen(self):
        with self.saved_book() as (_, uri):
            with Session(uri) as session:
                original = self.add_transaction(session.book)
                reversal = original.Reverse()
                reversal_id = reversal.GetGUID().to_string()
            with Session(uri) as reopened:
                account = reopened.book.get_root_account().lookup_by_name("A")
                splits = account.GetSplitList()
                self.assertEqual(len(splits), 2)
                self.assertTrue(account.GetBalance().zero_p())
                original = next(s.GetParent() for s in splits if s.GetAmount().positive_p())
                reversal = original.GetReversedBy()
                self.assertIsNotNone(reversal)
                self.assertEqual(reversal.GetGUID().to_string(), reversal_id)

    def test_save_as_after_pending_deletion(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as writer:
            copy_uri = "sqlite3://" + str(path.with_name("copy.gnucash"))
            source = Session(uri)
            try:
                tx = self.add_transaction(source.book)
                writer.execute("BEGIN IMMEDIATE")
                tx.BeginEdit()
                tx.Destroy()
                tx.CommitEdit()
                writer.rollback()
                source.ensure_all_data_loaded()
                self.assertTrue(core.qof_book_session_not_saved(source.book.instance))
                with Session(copy_uri, SessionOpenMode.SESSION_NEW_STORE) as target:
                    source.swap_data(target)
            finally:
                source.end()
                source.destroy()
            with Session(copy_uri) as reopened:
                self.assertEqual(len(reopened.book.get_root_account().lookup_by_name("A").GetSplitList()), 0)
            self.assertEqual(writer.execute("SELECT description FROM transactions").fetchall(), [("before",)])

    def test_transaction_survives_write_lock_and_later_conflict(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as writer:
            with Session(uri) as session:
                book = session.book
                root = book.get_root_account()
                transaction = self.add_transaction(book)
                writer.execute("BEGIN IMMEDIATE")
                transaction.BeginEdit()
                transaction.SetDescription("after")
                transaction.CommitEdit()
                self.assertEqual(transaction.GetDescription(), "after")
                self.assertTrue(core.qof_book_session_not_saved(book.instance))
                writer.rollback()
                session.ensure_all_data_loaded()
                self.assertEqual(transaction.GetDescription(), "after")
                self.assertTrue(core.qof_book_session_not_saved(book.instance))
                root.lookup_by_name("B").SetDescription("also pending")
                session.save()
            with Session(uri) as reopened:
                account = reopened.book.get_root_account().lookup_by_name("B")
                self.assertEqual(account.GetDescription(), "also pending")
                transaction = account.GetSplitList()[0].GetParent()
                self.assertEqual(transaction.GetDescription(), "after")
                writer.execute("UPDATE accounts SET code='external' WHERE name='A'")
                writer.commit()
                transaction.BeginEdit()
                transaction.SetDescription("local after conflict")
                transaction.CommitEdit()
                self.assertEqual(transaction.GetDescription(), "local after conflict")
                self.assertFalse(transaction.IsOpen())
                self.assertTrue(core.qof_book_session_not_saved(reopened.book.instance))
                with self.assertRaises(GnuCashBackendException) as failed:
                    reopened.save()
                self.assertIn(core.ERR_BACKEND_MODIFIED, failed.exception.errors)
                copy_uri = "sqlite3://" + str(path.with_name("copy.gnucash"))
                with Session(copy_uri, SessionOpenMode.SESSION_NEW_STORE) as copy:
                    reopened.swap_data(copy)
            with Session(copy_uri) as saved:
                account = saved.book.get_root_account().lookup_by_name("B")
                self.assertEqual(account.GetSplitList()[0].GetParent().GetDescription(), "local after conflict")
            self.assertEqual(writer.execute("SELECT description FROM transactions").fetchone(), ("after",))
            self.assertEqual(writer.execute("SELECT code FROM accounts WHERE name='A'").fetchone(), ("external",))

    def test_cancelled_close_respects_external_write(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path)) as other:
            session = Session(uri)
            other.execute("BEGIN")
            other.execute("SELECT * FROM accounts").fetchall()
            session.book.get_root_account().lookup_by_name("A").SetDescription("pending")
            with self.assertRaises(GnuCashBackendException):
                session.end()
            other.rollback()
            other.execute("UPDATE accounts SET description='external' WHERE name='B'")
            other.commit()
            with self.assertRaises(GnuCashBackendException) as failed:
                session.save()
            self.assertIn(core.ERR_BACKEND_MODIFIED, failed.exception.errors)
            self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
            session.end()
            session.destroy()
            with Session(uri) as reopened:
                self.assertEqual(reopened.book.get_root_account().lookup_by_name("B")
                                 .GetDescription(), "external")

    def test_full_save_with_rejected_price(self):
        # Install an authorizer on the SQLite connection opened inside libdbi.
        # Reject exactly one price insert; allow all subsequent SQL and cleanup.
        library = find_library("sqlite3")
        if not library:
            self.skipTest("SQLite library unavailable for fault injection")
        sql = ctypes.CDLL(library)
        ptr, integer, string = ctypes.c_void_p, ctypes.c_int, ctypes.c_char_p
        authorizer = ctypes.CFUNCTYPE(integer, ptr, integer, string, string, string, string)
        initializer = ctypes.CFUNCTYPE(integer, ptr, ptr, ptr)
        sql.sqlite3_set_authorizer.argtypes = [ptr, authorizer, ptr]
        sql.sqlite3_auto_extension.argtypes = sql.sqlite3_cancel_auto_extension.argtypes = [initializer]
        denied = []

        @authorizer
        def reject_price(context, action, table, column, database, trigger):
            if not denied and action == sqlite3.SQLITE_INSERT and table == b"prices":
                denied.append(True)
                return sqlite3.SQLITE_DENY
            return sqlite3.SQLITE_OK

        @initializer
        def install(db, error, api):
            return sql.sqlite3_set_authorizer(db, reject_price, None)

        self.assertEqual(sql.sqlite3_auto_extension(install), sqlite3.SQLITE_OK)
        self.addCleanup(sql.sqlite3_cancel_auto_extension, install)
        for existing in (None, "sqlite3", "xml"):
            with self.subTest(existing=existing), tempfile.TemporaryDirectory() as directory:
                denied.clear()
                path = Path(directory) / "book.gnucash"
                uri = "sqlite3://" + str(path)
                mode = SessionOpenMode.SESSION_NEW_STORE
                if existing:
                    with Session(existing + "://" + str(path), mode) as old:
                        old.book.get_root_account().SetDescription("original destination")
                    if existing == "sqlite3":
                        with closing(sqlite3.connect(path)) as db:
                            db.execute('CREATE TABLE "old metadata_back" (note TEXT)')
                            db.execute("INSERT INTO [old metadata_back] VALUES ('keep on failure')")
                            db.commit()
                    original = path.read_bytes()
                    mode = SessionOpenMode.SESSION_NEW_OVERWRITE

                source = Session()
                book = source.book
                table = book.get_table()
                price = GncPrice(book)
                price.set_commodity(table.lookup("CURRENCY", "EUR"))
                price.set_currency(table.lookup("CURRENCY", "USD"))
                price.set_time64(datetime(2025, 1, 1))
                price.set_value(GncNumeric(11, 10))
                price.set_typestr("last")
                self.assertTrue(book.get_price_db().add_price(price))
                book.get_root_account().SetDescription("full save test")
                try:
                    with Session(uri, mode) as session:
                        source.swap_data(session)
                        with self.assertRaises(GnuCashBackendException):
                            session.save()
                        self.assertTrue(denied)
                        self.assertTrue(core.qof_book_session_not_saved(book.instance))
                        if existing == "xml":
                            self.assertEqual(path.read_bytes(), original)
                        else:
                            with closing(sqlite3.connect(path)) as db:
                                if existing:
                                    self.assertEqual(db.execute("SELECT description FROM accounts WHERE account_type='ROOT' AND description='original destination'").fetchall(),
                                                     [("original destination",)])
                                    self.assertEqual(db.execute("SELECT note FROM [old metadata_back]").fetchall(),
                                                     [("keep on failure",)])
                                else:
                                    self.assertIsNone(db.execute(
                                        "SELECT name FROM sqlite_master WHERE name='books'").fetchone())
                        session.save()
                        self.assertFalse(core.qof_book_session_not_saved(book.instance))
                        book.get_root_account().SetDescription("edit after retry")
                finally:
                    source.destroy()
                with Session(uri) as reopened:
                    self.assertEqual(reopened.book.get_root_account().GetDescription(), "edit after retry")
                with closing(sqlite3.connect(path)) as db:
                    self.assertEqual(db.execute("SELECT value_num,value_denom FROM prices").fetchall(), [(11, 10)])
                    self.assertIsNone(db.execute("SELECT name FROM sqlite_master WHERE name='old metadata_back'").fetchone())
                    self.assertEqual(db.execute("SELECT COUNT(*) FROM gnclock").fetchone(), (0,))

    def test_conversion_keeps_a_concurrent_destination_edit(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "old.gnucash"
            xml_uri = "xml://" + str(path)
            with Session(xml_uri, SessionOpenMode.SESSION_NEW_STORE) as initial:
                initial.book.get_root_account().SetDescription("original")
            source = Session()
            source.book.get_root_account().SetDescription("copy")
            target = Session("sqlite3://" + str(path), SessionOpenMode.SESSION_NEW_OVERWRITE)
            try:
                with Session(xml_uri) as editor:
                    editor.book.get_root_account().SetDescription("changed since overwrite confirmation")
                updated = path.read_bytes()
                source.swap_data(target)
                with self.assertRaises(GnuCashBackendException) as failed:
                    target.save()
                self.assertIn(core.ERR_BACKEND_MODIFIED, failed.exception.errors)
                self.assertTrue(core.qof_book_session_not_saved(target.book.instance))
                self.assertEqual(path.read_bytes(), updated)
            finally:
                target.end()
                target.destroy()
                source.destroy()

    def test_save_as_source_reservation(self):
        with self.saved_book() as (path, uri), closing(sqlite3.connect(path, timeout=0)) as reader:
            with Session(uri) as session:
                reader.execute("BEGIN")
                reader.execute("SELECT * FROM accounts").fetchall()
                session.book.get_root_account().lookup_by_name("A").SetDescription("pending")
                self.assertFalse(core.qof_session_prepare_save_as(session.instance))
                self.assertTrue(core.qof_book_session_not_saved(session.book.instance))
                reader.rollback()
                self.assertTrue(core.qof_session_prepare_save_as(session.instance))
                with self.assertRaises(sqlite3.OperationalError):
                    reader.execute("SELECT * FROM gnclock").fetchall()
                self.assertTrue(core.qof_session_cancel_save_as(session.instance))
                self.assertEqual(reader.execute("SELECT count(*) FROM gnclock").fetchone(), (1,))
                session.save()
            with Session(uri) as restored:
                self.assertEqual(restored.book.get_root_account().lookup_by_name("A").GetDescription(), "pending")
            self.assertEqual(reader.execute("SELECT count(*) FROM gnclock").fetchone(), (0,))

    def test_conversion_respects_open_destination(self):
        for old_type, new_type in (("xml", "sqlite3"), ("sqlite3", "xml")):
            with self.subTest(old_type=old_type), tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "target.gnucash"
                uri = old_type + "://" + str(path)
                with Session(uri, SessionOpenMode.SESSION_NEW_STORE) as initial:
                    initial.book.get_root_account().SetDescription("original")
                with Session(uri) as owner:
                    copy = Session(new_type + "://" + str(path), SessionOpenMode.SESSION_NEW_OVERWRITE)
                    try:
                        copy.book.get_root_account().SetDescription("replacement")
                        with self.assertRaises(GnuCashBackendException) as failed:
                            copy.save()
                        self.assertIn(core.ERR_BACKEND_LOCKED, failed.exception.errors)
                    finally:
                        copy.end()
                        copy.destroy()
                    owner.book.get_root_account().SetDescription("owner edit")
                with Session(uri) as reopened:
                    self.assertEqual(reopened.book.get_root_account().GetDescription(), "owner edit")

    def test_account_edit(self):
        self.exercise_retry("account")

    def test_full_rewrite(self):
        self.exercise_retry("rewrite")

    def test_transaction_edit(self):
        self.exercise_retry("transaction")


if __name__ == "__main__":
    unittest.main()
