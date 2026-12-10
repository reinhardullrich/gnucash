// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>
#include <gtest/gtest.h>
#include <libguile.h>
#include <glib/gstdio.h>
#include "gnc-engine.h"
#include "gnc-locale-utils.h"
#include "gnc-ui-util.h"
#include "gnc-session.h"
#include "gncCustomer.h"
#include "dialog-bi-import.h"

TEST(InvoiceImport, InvalidAmountRejectsWholeInvoice)
{
    scm_init_guile();
    gnc_engine_init(0, nullptr);
    auto book = gnc_get_current_book();
    auto customer = gncCustomerCreate(book);
    gncCustomerSetID(customer, "C1");
    auto income = xaccMallocAccount(book);
    xaccAccountSetName(income, "Income");
    xaccAccountSetType(income, ACCT_TYPE_INCOME);
    gnc_account_append_child(gnc_get_current_root_account(), income);

    GType types[N_COLUMNS];
    for (auto& type : types) type = G_TYPE_STRING;
    g_autoptr(GtkListStore) store = gtk_list_store_newv(N_COLUMNS, types);
    auto append = [&](const char* id, const char* quantity, const char* price, const char* discount) {
        GtkTreeIter iter;
        gtk_list_store_append(store, &iter);
        for (int col = 0; col < N_COLUMNS; ++col)
            gtk_list_store_set(store, &iter, col, "", -1);
        gtk_list_store_set(store, &iter, ID, id, OWNER_ID, "C1", ACCOUNT, "Income",
                           QUANTITY, quantity, PRICE, price, DISCOUNT, discount, -1);
        return iter;
    };
    append("invalid price", "1", "25", "");
    append("", "2", "25.0O", "");
    append("control in price", "1", "7\x1f" "5", "");
    append("invalid quantity", "2 units", "25", "");
    auto group = gnc_localeconv()->mon_thousands_sep;
    if (*group)
    {
        auto wrong = std::string("1") + group + "25";
        append("invalid grouping", "1", wrong.c_str(), "");
    }
    append("invalid discount", "2", "25", "5x");
    auto unknown_tax = append("invalid tax", "1", "25", "");
    gtk_list_store_set(store, &unknown_tax, TAXABLE, "yes", TAX_TABLE, "Unknown", -1);
    auto bad_flag = append("bad taxable flag", "1", "25", "");
    gtk_list_store_set(store, &bad_flag, TAXABLE, "yesterday", -1);
    bad_flag = append("bad tax included flag", "1", "25", "");
    gtk_list_store_set(store, &bad_flag, TAXINCLUDED, "ues", -1);
    append("valid", "", "25", "0");
    g_autoptr(GString) info = g_string_new(nullptr);
    guint fixed{}, ignored{};
    char type[] = "INVOICE";
    gnc_bi_import_fix_bis(store, &fixed, &ignored, info, type);
    EXPECT_EQ(*group ? 9u : 8u, ignored);
    GtkTreeIter remaining;
    auto model = GTK_TREE_MODEL(store);
    ASSERT_EQ(1, gtk_tree_model_iter_n_children(model, nullptr));
    ASSERT_TRUE(gtk_tree_model_get_iter_first(model, &remaining));
    g_autofree char* id = nullptr;
    g_autofree char* quantity = nullptr;
    gtk_tree_model_get(model, &remaining, ID, &id, QUANTITY, &quantity, -1);
    EXPECT_STREQ("valid", id);
    EXPECT_STREQ("1", quantity);
    gnc_clear_current_session();
}

TEST(InvoiceImport, LongItemStaysOnOneRow)
{
    g_autofree char* path = nullptr;
    auto fd = g_file_open_tmp("gnc-long-invoice-XXXXXX", &path, nullptr);
    ASSERT_GE(fd, 0);
    g_close(fd, nullptr);
    std::string description(1600, 'a');
    auto csv = description + ";75\r\nlast;25";
    ASSERT_TRUE(g_file_set_contents(path, csv.c_str(), csv.size(), nullptr));
    GType types[N_COLUMNS];
    for (auto& type : types) type = G_TYPE_STRING;
    g_autoptr(GtkListStore) store = gtk_list_store_newv(N_COLUMNS, types);
    bi_import_stats stats{};
    auto result = gnc_bi_import_read_file(path, "^(?<desc>[^;]+);(?<price>[0-9]+)$",
                                          store, 0, &stats);
    g_unlink(path);
    ASSERT_EQ(RESULT_OK, result);
    g_string_free(stats.ignored_lines, TRUE);
    EXPECT_EQ(2u, stats.n_imported);
    EXPECT_EQ(0u, stats.n_ignored);
    GtkTreeIter iter;
    ASSERT_TRUE(gtk_tree_model_get_iter_first(GTK_TREE_MODEL(store), &iter));
    g_autofree char* desc = nullptr;
    g_autofree char* price = nullptr;
    gtk_tree_model_get(GTK_TREE_MODEL(store), &iter, DESC, &desc, PRICE, &price, -1);
    EXPECT_STREQ(description.c_str(), desc);
    EXPECT_STREQ("75", price);
}

TEST(InvoiceImport, QuotedRecordsPreserveNotesAndRejectIncompleteInvoices)
{
    g_autofree char* path = nullptr;
    auto fd = g_file_open_tmp("gnc-quoted-invoice-XXXXXX", &path, nullptr);
    ASSERT_GE(fd, 0);
    g_close(fd, nullptr);
    GType types[N_COLUMNS];
    for (auto& type : types) type = G_TYPE_STRING;
    g_autoptr(GtkListStore) store = gtk_list_store_newv(N_COLUMNS, types);
    for (char separator : {';', ','})
    {
        auto pattern = separator == ';' ? gnc_bi_semicolon_quoted : gnc_bi_comma_quoted;
        std::string csv;
        for (const char* field : {"INV", "", "C1", "", "\"PO \"\"A\"\"\"", "", "\"first\r\nsecond\"",
                                  "", "Service", "1", "75", "", "", "", "no", "no", "", "", "", "", "", ""})
        {
            if (!csv.empty()) csv += separator;
            csv += field;
        }
        csv += "\r\n";
        ASSERT_TRUE(g_file_set_contents(path, csv.c_str(), csv.size(), nullptr));
        ASSERT_EQ(RESULT_OK, gnc_bi_import_read_file(path, pattern, store, 0, nullptr));
        auto model = GTK_TREE_MODEL(store);
        GtkTreeIter iter;
        ASSERT_TRUE(gtk_tree_model_get_iter_first(model, &iter));
        g_autofree char *description = nullptr, *notes = nullptr, *price = nullptr;
        gtk_tree_model_get(model, &iter, DESC, &description, NOTES, &notes, PRICE, &price, -1);
        EXPECT_STREQ("first\nsecond", description);
        EXPECT_STREQ("PO \"A\"", notes);
        EXPECT_STREQ("75", price);
        gtk_list_store_clear(store);

        auto damaged = csv;
        damaged.replace(csv.find("75"), 2, "7\x1f" "5");
        ASSERT_TRUE(g_file_set_contents(path, damaged.c_str(), damaged.size(), nullptr));
        ASSERT_EQ(RESULT_OK, gnc_bi_import_read_file(path, pattern, store, 0, nullptr));
        ASSERT_TRUE(gtk_tree_model_get_iter_first(model, &iter));
        g_autofree char *damaged_price = nullptr;
        gtk_tree_model_get(model, &iter, PRICE, &damaged_price, -1);
        EXPECT_STREQ("7\x1f" "5", damaged_price);
        gtk_list_store_clear(store);

        for (const char* bad_row : {"\"unterminated", "too few columns"})
        {
            auto broken = csv + bad_row;
            ASSERT_TRUE(g_file_set_contents(path, broken.c_str(), broken.size(), nullptr));
            EXPECT_EQ(RESULT_INVALID_CSV, gnc_bi_import_read_file(path, pattern, store, 0, nullptr));
            EXPECT_EQ(0, gtk_tree_model_iter_n_children(model, nullptr));
        }
    }
    g_unlink(path);
}
