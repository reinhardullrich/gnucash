// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>
#include <gtest/gtest.h>
#include <string>
#include "gnc-engine.h"
#include "gnc-log-replay.h"
#include "TransLog.h"

TEST(LogReplay, CompleteCurrencyAndSplitSnapshot)
{
    gnc_engine_init(0, nullptr);
    auto book = qof_book_new();
    auto table = gnc_commodity_table_get_table(book);
    auto make_account = [&](const char* name) {
        auto account = xaccMallocAccount(book);
        xaccAccountSetCommodity(account, gnc_commodity_table_lookup(table, "CURRENCY", name));
        xaccAccountSetType(account, ACCT_TYPE_BANK);
        gnc_account_append_child(gnc_book_get_root_account(book), account);
        return account;
    };
    auto euros = make_account("EUR");
    auto dollars = make_account("USD");
    auto row = [&](const char* id, Account* acct, const char* memo, const char* amount, const char* value) {
        g_autofree char* guid = guid_to_string(xaccAccountGetGUID(acct));
        return std::string("C\t00000000000000000000000000000001\t") + id + "\t\t\t\t" + guid +
            "\t\t\tTransfer\t\t" + memo + "\t\tn\t" + amount + "\t" + value + "\t\tCURRENCY::USD\n";
    };
    auto debit = row("00000000000000000000000000000002", euros, "", "90/1", "100/1");
    auto credit = row("00000000000000000000000000000003", dollars, "", "-100/1", "-100/1");
    auto replay = [&](const std::string& body, const char* header = GNC_TRANS_LOG_CURRENCY_HEADER) {
        auto file = tmpfile();
        if (!file) return false;
        fprintf(file, "%s\n===== START\n", header);
        fputs(body.c_str(), file);
        rewind(file);
        bool success = !gnc_replay_log(file, book);
        fclose(file);
        return success;
    };
    EXPECT_FALSE(replay(debit));
    ASSERT_EQ(nullptr, xaccAccountGetSplitList(euros));
    ASSERT_TRUE(replay(debit + credit + "===== END\n"));
    auto split = GNC_SPLIT(xaccAccountGetSplitList(euros)->data);
    auto txn = xaccSplitGetParent(split);
    EXPECT_EQ(xaccAccountGetCommodity(dollars), xaccTransGetCurrency(txn));
    EXPECT_TRUE(gnc_numeric_equal(xaccSplitGetAmount(split), gnc_numeric_create(90, 1)));
    EXPECT_TRUE(gnc_numeric_equal(xaccSplitGetValue(split), gnc_numeric_create(100, 1)));

    xaccTransBeginEdit(txn);
    xaccSplitSetMemo(split, "old memo");
    xaccTransSetNotes(txn, "old notes");
    auto extra = xaccMallocSplit(book);
    xaccSplitSetAccount(extra, dollars);
    xaccSplitSetParent(extra, txn);
    xaccTransCommitEdit(txn);
    ASSERT_EQ(3, xaccTransCountSplits(txn));
    ASSERT_TRUE(replay(debit + credit + "===== END\n"));
    EXPECT_EQ(2, xaccTransCountSplits(txn));
    EXPECT_STREQ("", xaccSplitGetMemo(split));
    EXPECT_FALSE(xaccTransGetNotes(txn) && *xaccTransGetNotes(txn));
    auto void_row = [&](const char* id, Account* acct, const char* amount, const char* value) {
        auto line = row(id, acct, "literal%2509%09memo", "0/1", "0/1");
        line.replace(line.find("\tn\t"), 3, "\tv\t");
        line.pop_back();
        return line + "\t1685620800\tduplicate%0Aentry\told%0Anotes\tVoided\t" +
            amount + "\t" + value + "\n";
    };
    auto void_debit = void_row("00000000000000000000000000000002", euros, "90/1", "100/1");
    auto void_credit = void_row("00000000000000000000000000000003", dollars, "-100/1", "-100/1");
    ASSERT_TRUE(replay(void_debit + void_credit + "===== END\n", GNC_TRANS_LOG_VOID_HEADER));
    EXPECT_EQ(1685620800, xaccTransGetVoidTime(txn));
    EXPECT_STREQ("duplicate\nentry", xaccTransGetVoidReason(txn));
    EXPECT_STREQ("literal%09\tmemo", xaccSplitGetMemo(split));
    xaccTransUnvoid(txn);
    EXPECT_STREQ("old\nnotes", xaccTransGetNotes(txn));
    EXPECT_TRUE(gnc_numeric_equal(xaccSplitGetValue(split), gnc_numeric_create(100, 1)));
    EXPECT_TRUE(gnc_numeric_equal(xaccSplitGetAmount(split), gnc_numeric_create(90, 1)));
    auto linked = [](std::string line, const char* link, const char* lot) {
        line.pop_back();
        return line + "\t\t\t\t\t\t\t" + link + "\t" + lot + "\n";
    };
    auto updated = linked(debit, "file:///new%2520receipt", "");
    auto other = linked(credit, "file:///new%2520receipt", "");
    ASSERT_TRUE(replay(updated + other + "===== END\n", GNC_TRANS_LOG_HEADER));
    EXPECT_STREQ("file:///new%20receipt", xaccTransGetDocLink(txn));
    EXPECT_FALSE(replay(linked(debit, "", "000000000000000000000000000000ff") +
                        linked(credit, "", "") + "===== END\n", GNC_TRANS_LOG_HEADER));
    EXPECT_STREQ("file:///new%20receipt", xaccTransGetDocLink(txn));
    ASSERT_TRUE(replay(linked(debit, "", "") + linked(credit, "", "") + "===== END\n",
                       GNC_TRANS_LOG_HEADER));
    EXPECT_FALSE(xaccTransGetDocLink(txn) && *xaccTransGetDocLink(txn));
    qof_book_destroy(book);
}
