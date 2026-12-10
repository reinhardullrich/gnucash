/********************************************************************\
 * gtest-gnc-imp-props-tx.cpp - Tests using fixture                 *
 *                              GncImpPropsTxTest                   *
 *                                                                  *
 * Copyright (c) 2015 Geert Janssens <geert@kobaltwit.be>           *
 *                                                                  *
 * This program is free software; you can redistribute it and/or    *
 * modify it under the terms of the GNU General Public License as   *
 * published by the Free Software Foundation; either version 2 of   *
 * the License, or (at your option) any later version.              *
 *                                                                  *
 * This program is distributed in the hope that it will be useful,  *
 * but WITHOUT ANY WARRANTY; without even the implied warranty of   *
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the    *
 * GNU General Public License for more details.                     *
 *                                                                  *
 * You should have received a copy of the GNU General Public License*
 * along with this program; if not, contact:                        *
 *                                                                  *
 * Free Software Foundation           Voice:  +1-617-542-5942       *
 * 51 Franklin Street, Fifth Floor    Fax:    +1-617-542-2652       *
 * Boston, MA  02110-1301,  USA       gnu@gnu.org                   *
\********************************************************************/

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wcpp"
#include <gtest/gtest.h>
#pragma GCC diagnostic pop


#include <config.h>

#include <gnc-datetime.hpp>

#include <gnc-imp-props-tx.hpp>
#include <gnc-imp-props-price.hpp>
#include <gnc-engine.h>
#include <qofbook.h>
#include <engine-helpers.h>
#include <gnc-ui-util.h>

// Test fixture for tests without bayesian matching
class GncImpPropsTxTest : public testing::Test
{
protected:
    void SetUp()
    {
    }

    void TearDown()
    {
    }

};



/* Tests using fixture GncImpPropsTxTest */

extern GncNumeric parse_monetary (const std::string &str, int currency_format);

//! Test for function parse_monetary (const std::string &str, int currency_format)
TEST_F(GncImpPropsTxTest, ParseMonetary)
{

    using namespace testing;

    /* Empty string */
    auto value = parse_monetary ("", 1);
    EXPECT_EQ (value, (GncNumeric {0, 1}));

    /* No digits in string */
    EXPECT_THROW (parse_monetary ("abc", 1), std::invalid_argument);

    /* Tests using currency_format "Period" (1) */
    value = parse_monetary ("1,000.00", 1);
    EXPECT_EQ (value, (GncNumeric {100000, 100}));
    value = parse_monetary ("-1,001.00", 1);
    EXPECT_EQ (value, (GncNumeric {-100100, 100}));
    value = parse_monetary ("-1,002.00$", 1);
    EXPECT_EQ (value, (GncNumeric {-100200, 100}));
    // 798334 - Importing transactions from CSV with space as thousand separator
    value = parse_monetary ("1 000 003.00", 1);
    EXPECT_EQ (value, (GncNumeric {100000300, 100}));
    auto input = "1\u202F000\u202F004.00"; // Using Polish thousand separator
    value = parse_monetary (input, 1);
    EXPECT_EQ (value, (GncNumeric {100000400, 100}));
    // Bug 798572 - Parse numbers with two minus signs as a positive numbers
    value = parse_monetary ("--1,005.00", 1);
    EXPECT_EQ (value, (GncNumeric {100500, 100}));

    /* Tests using currency_format "Comma" (2) */
    value = parse_monetary ("2.000,00", 2);
    EXPECT_EQ (value, (GncNumeric {200000, 100}));
    // 798334 - Importing transactions from CSV with space as thousand separator
    value = parse_monetary ("2 000 001,00", 2);
    EXPECT_EQ (value, (GncNumeric {200000100, 100}));
    input = "2\u202F000\u202F002,00"; // Using Polish thousand separator
    value = parse_monetary (input, 2);
    EXPECT_EQ (value, (GncNumeric {200000200, 100}));

    EXPECT_EQ(parse_monetary("10000000.000000000000", 1), GncNumeric(10000000));
    EXPECT_EQ(parse_monetary("1.2345e3", 1), GncNumeric(2469, 2));
    EXPECT_EQ(parse_monetary("1 234,50", 2), GncNumeric(2469, 2));
    EXPECT_EQ(parse_monetary("0.0000000000005", 1), GncNumeric(1, INT64_C(2000000000000)));
    EXPECT_EQ(parse_monetary("($1,234.50)", 1), GncNumeric(-2469, 2));
    EXPECT_THROW(parse_monetary("1.23e", 1), std::invalid_argument);
    EXPECT_THROW(parse_monetary("1 23", 2), std::invalid_argument);
    EXPECT_THROW(parse_monetary("10.00oops", 1), std::invalid_argument);
    EXPECT_THROW(parse_monetary("1e40", 1), std::invalid_argument);

    /* Things that will throw */
    EXPECT_THROW (parse_monetary ("3000.00.01", 1), std::invalid_argument);
};

TEST_F(GncImpPropsTxTest, MultisplitRequiresDatedParent)
{
    using T = GncTransPropType;
    auto header = std::make_shared<GncPreTrans>(0, true);
    header->set(T::DESCRIPTION, "Transfer");
    EXPECT_TRUE(header->errors().count(T::DATE));
    GncPreTrans continuation(0, true);
    header->set(T::DATE, "2025-11-18");
    EXPECT_TRUE(header->errors().empty());
    EXPECT_TRUE(continuation.is_part_of(header));
}

TEST_F(GncImpPropsTxTest, ValidateMappedAmounts)
{
    using T = GncTransPropType;
    gnc_engine_init(0, nullptr);
    auto book = qof_book_new();
    auto eur = gnc_commodity_table_lookup(gnc_commodity_table_get_table(book), "CURRENCY", "EUR");
    auto account = xaccMallocAccount(book);
    xaccAccountSetCommodity(account, eur);
    GncPreSplit split(0, 1);
    split.set_pre_trans(std::make_shared<GncPreTrans>(0, false));
    split.set_account(account);
    auto valid = [&](const std::string& debit, const std::string& credit) {
        split.set(T::AMOUNT, debit);
        split.set(T::AMOUNT_NEG, credit);
        auto errors = split.errors();
        split.validate_amounts(errors, {debit, credit}, {T::AMOUNT, T::AMOUNT_NEG}, eur);
        return errors.empty();
    };
    EXPECT_FALSE(valid("", ""));
    EXPECT_FALSE(valid("£40", ""));
    EXPECT_FALSE(valid("", "0.004"));
    EXPECT_TRUE(valid("", "0.01"));
    EXPECT_TRUE(valid("€40", ""));
    EXPECT_TRUE(valid("0", ""));
    qof_book_destroy(book);
}

TEST_F(GncImpPropsTxTest, RejectConflictingTransferAmount)
{
    using T = GncTransPropType;
    gnc_engine_init(0, nullptr);
    auto book = gnc_get_current_book();
    auto eur = gnc_commodity_table_lookup(gnc_commodity_table_get_table(book), "CURRENCY", "EUR");
    auto account = xaccMallocAccount(book);
    xaccAccountSetName(account, "Transfer test");
    xaccAccountSetCommodity(account, eur);
    gnc_account_append_child(gnc_book_get_root_account(book), account);
    GncPreSplit split(0, 1);
    split.set_pre_trans(std::make_shared<GncPreTrans>(0, false));
    split.set_account(account);
    split.set(T::TACCOUNT, "Transfer test");
    split.set(T::AMOUNT, "75");
    auto check = [&](const char* amount) {
        split.set(T::TAMOUNT, amount);
        auto errors = split.errors();
        split.validate_amounts(errors, {"75", amount}, {T::AMOUNT, T::TAMOUNT}, eur);
        return errors;
    };
    EXPECT_TRUE(check("-65").count(T::TAMOUNT));
    EXPECT_TRUE(check("-75").empty());
    split.set(T::VALUE, "65");
    EXPECT_TRUE(check("-65").count(T::VALUE));
    split.set(T::VALUE, "75");
    EXPECT_TRUE(check("-75").empty());
    xaccAccountBeginEdit(account);
    xaccAccountDestroy(account);
}

TEST_F(GncImpPropsTxTest, ThreeCurrencyTransferUsesSourcePrice)
{
    using T = GncTransPropType;
    gnc_engine_init(0, nullptr);
    auto book = gnc_get_current_book();
    auto table = gnc_commodity_table_get_table(book);
    auto eur = gnc_commodity_table_lookup(table, "CURRENCY", "EUR");
    auto make_account = [&](const char* name, const char* currency) {
        auto acct = xaccMallocAccount(book);
        xaccAccountSetName(acct, name);
        xaccAccountSetCommodity(acct, gnc_commodity_table_lookup(table, "CURRENCY", currency));
        gnc_account_append_child(gnc_book_get_root_account(book), acct);
        return acct;
    };
    auto usd = make_account("USD source", "USD");
    auto gbp = make_account("GBP destination", "GBP");
    auto pre = std::make_shared<GncPreTrans>(0, false);
    GncPreSplit split(0, 1);
    split.set_pre_trans(pre);
    split.set_account(usd);
    split.set(T::TACCOUNT, "GBP destination");
    split.set(T::AMOUNT, "120");
    split.set(T::TAMOUNT, "-100");
    ErrMap errors;
    split.validate_amounts(errors, {}, {}, eur);
    EXPECT_TRUE(errors.count(T::VALUE));
    split.set(T::PRICE, "1.10");
    auto tx = xaccMallocTransaction(book);
    xaccTransBeginEdit(tx);
    xaccTransSetCurrency(tx, eur);
    auto draft = std::make_shared<DraftTransaction>(tx);
    split.create_split(draft);
    EXPECT_EQ(GncNumeric(132), GncNumeric(xaccSplitGetValue(xaccTransGetSplit(tx, 0))));
    EXPECT_EQ(GncNumeric(-100), GncNumeric(xaccSplitGetAmount(xaccTransGetSplit(tx, 1))));
    xaccTransCommitEdit(tx);
    draft.reset();
    for (auto acct : {usd, gbp})
    {
        xaccAccountBeginEdit(acct);
        xaccAccountDestroy(acct);
    }
}

TEST_F(GncImpPropsTxTest, ExactPriceStored)
{
    gnc_engine_init(0, nullptr);
    auto book = qof_book_new();
    auto table = gnc_commodity_table_get_table(book);
    auto from = gnc_commodity_table_lookup(table, "CURRENCY", "EUR");
    auto to = gnc_commodity_table_lookup(table, "CURRENCY", "USD");
    auto db = gnc_pricedb_get_db(book);
    struct Example { const char* text; int format; GncNumeric expected; };
    for (const auto& example : {Example{"10000000.000000000000", 1, GncNumeric(10000000)},
                                Example{"1.2345e3", 1, GncNumeric(2469, 2)},
                                Example{"1 234,50", 2, GncNumeric(2469, 2)},
                                Example{"0.0000000000005", 1, GncNumeric(1, INT64_C(2000000000000))}})
    {
        GncImportPrice row(0, example.format);
        row.set_from_commodity(from);
        row.set_to_currency(to);
        row.set(GncPricePropType::DATE, "2026-01-02", true);
        row.set(GncPricePropType::AMOUNT, example.text, true);
        ASSERT_NE(FAILED, row.create_price(book, db, true));
        auto price = gnc_pricedb_lookup_latest(db, from, to);
        ASSERT_NE(nullptr, price);
        EXPECT_EQ(example.expected, GncNumeric(gnc_price_get_value(price)));
        gnc_price_unref(price);
    }
    GncImportPrice mismatch(0, 1);
    mismatch.set_from_commodity(from);
    mismatch.set_to_currency(to);
    mismatch.set(GncPricePropType::DATE, "2026-01-02", true);
    mismatch.set(GncPricePropType::AMOUNT, "£40", true);
    EXPECT_FALSE(mismatch.errors().empty());
    EXPECT_FALSE(mismatch.verify_essentials().empty());
    qof_book_destroy(book);
}
