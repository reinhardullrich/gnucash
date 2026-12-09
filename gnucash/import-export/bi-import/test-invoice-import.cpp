// SPDX-License-Identifier: GPL-2.0-or-later
#include <config.h>
#include <gtest/gtest.h>
#include <libguile.h>
#include "gnc-engine.h"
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
    };
    append("invalid price", "1", "25", "");
    append("", "2", "25.0O", "");
    append("invalid quantity", "2 units", "25", "");
    append("invalid discount", "2", "25", "5x");
    append("valid", "", "25", "0");
    g_autoptr(GString) info = g_string_new(nullptr);
    guint fixed{}, ignored{};
    char type[] = "INVOICE";
    gnc_bi_import_fix_bis(store, &fixed, &ignored, info, type);
    EXPECT_EQ(4u, ignored);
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
