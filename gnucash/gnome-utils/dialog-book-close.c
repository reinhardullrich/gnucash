/********************************************************************\
 * dialog-book-close.c -- dialog for helping the user close the     *
 *                        book at the end of the year by adding     *
 *                        zero-izing splits to all Income and       *
 *                        Expense accounts                          *
 *                                                                  *
 * Copyright (C) 2007-8 Derek Atkins <derek@ihtfp.com>              *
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

#include <config.h>

#include <gtk/gtk.h>
#include <glib/gi18n.h>

#include "dialog-utils.h"
#include "gnc-engine.h"
#include "Transaction.h"
#include "Split.h"
#include "Account.h"
#include "gnc-ui.h"
#include "gnc-gui-query.h"
#include "dialog-book-close.h"
#include "gnc-account-sel.h"
#include "gnc-component-manager.h"
#include "gnc-date-edit.h"
#include "gnc-session.h"
#include "gnc-ui-util.h"

#define DIALOG_BOOK_CLOSE_CM_CLASS "dialog-book-close"

void gnc_book_close_response_cb(GtkDialog *, gint, GtkDialog *);

/* This static indicates the debugging module that this .o belongs to.  */
static QofLogModule log_module = GNC_MOD_GUI;

struct CloseBookWindow
{
    /* Passed in by the creator */
    QofBook* book;

    /* Parts of the dialog */
    GtkWidget* dialog;
    GtkWidget* close_date_widget;
    GtkWidget* income_acct_widget;
    GtkWidget* expense_acct_widget;
    GtkWidget* desc_widget;

    /* The final settings */
    time64 close_date;
    const char* desc;

    /* Component registration */
    gint component_manager_id;
};

struct ClosingAccounts
{
    Account *equity;
    GNCAccountType type;
    time64 day_end;
    GHashTable *groups;
};

struct ClosingSplit
{
    Account *account;
    gnc_numeric balance;
};

struct ClosingGroup
{
    GArray *splits;
    gnc_numeric total;
};

static void
free_closing_group (gpointer data)
{
    struct ClosingGroup *group = data;
    g_array_unref (group->splits);
    g_free (group);
}

static void
collect_closing_balance (Account *account, gpointer data)
{
    struct ClosingAccounts *closing = data;
    if (xaccAccountGetType (account) != closing->type)
        return;

    struct ClosingSplit split = {account, xaccAccountGetBalanceAsOfDate (account, closing->day_end)};
    if (gnc_numeric_zero_p (split.balance))
        return;

    gnc_commodity *currency = gnc_account_or_default_currency (account, NULL);
    struct ClosingGroup *group = g_hash_table_lookup (closing->groups, currency);
    if (!group)
    {
        group = g_new (struct ClosingGroup, 1);
        group->splits = g_array_new (FALSE, FALSE, sizeof (struct ClosingSplit));
        group->total = gnc_numeric_zero ();
        g_hash_table_insert (closing->groups, currency, group);
    }
    g_array_append_val (group->splits, split);
    group->total = gnc_numeric_add (group->total, split.balance,
                                    gnc_commodity_get_fraction (currency), GNC_HOW_RND_NEVER);
}

static Account *
closing_destination (const struct ClosingAccounts *closing, gnc_commodity *currency)
{
    if (g_hash_table_size (closing->groups) == 1 &&
        gnc_commodity_equal (currency, xaccAccountGetCommodity (closing->equity)))
        return closing->equity;

    /* Only a direct child belongs to the selected closing account. */
    GList *children = gnc_account_get_children (closing->equity);
    Account *destination = NULL;
    for (GList *node = children; node; node = node->next)
        if (g_strcmp0 (xaccAccountGetName (node->data), gnc_commodity_get_mnemonic (currency)) == 0)
        {
            destination = node->data;
            break;
        }
    g_list_free (children);
    return destination;
}

static gboolean
validate_closing (const struct ClosingAccounts *closing, GtkWindow *window)
{
    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init (&iter, closing->groups);
    while (g_hash_table_iter_next (&iter, &key, &value))
    {
        gnc_commodity *currency = key;
        struct ClosingGroup *group = value;
        Account *acc = closing_destination (closing, currency);
        if (acc && (xaccAccountGetType (acc) != ACCT_TYPE_EQUITY ||
                    !gnc_commodity_equal (currency, xaccAccountGetCommodity (acc)) ||
                    xaccAccountGetPlaceholder (acc)))
        {
            gnc_error_dialog (window, _("Select a posting equity account for %s. The destination for this currency is incompatible."),
                              gnc_commodity_get_mnemonic (currency));
            return FALSE;
        }
        int scu = acc ? xaccAccountGetCommoditySCU (acc) : gnc_commodity_get_fraction (currency);
        if (gnc_numeric_check (gnc_numeric_convert (group->total, scu, GNC_HOW_RND_NEVER)))
        {
            gnc_error_dialog (window, _("The closing amounts cannot be posted exactly in %s. Check the currency and the smallest fraction of the accounts."),
                              gnc_commodity_get_mnemonic (currency));
            return FALSE;
        }
    }
    return TRUE;
}

static void
add_closing_split (Transaction *txn, Account *account, gnc_numeric amount)
{
    Split *split = xaccMallocSplit (gnc_account_get_book (account));
    xaccSplitSetParent (split, txn);
    xaccAccountBeginEdit (account);
    xaccAccountInsertSplit (account, split);
    xaccSplitSetBaseValue (split, amount, xaccTransGetCurrency (txn));
    xaccAccountCommitEdit (account);
}

static void
post_closing (struct CloseBookWindow *cbw, const struct ClosingAccounts *closing)
{
    GHashTableIter iter;
    gpointer key, value;
    g_hash_table_iter_init (&iter, closing->groups);
    while (g_hash_table_iter_next (&iter, &key, &value))
    {
        gnc_commodity *currency = key;
        struct ClosingGroup *group = value;
        Account *acc = closing_destination (closing, currency);
        if (!acc)
        {
            const char *name = gnc_commodity_get_mnemonic (currency);
            acc = xaccMallocAccount (cbw->book);
            xaccAccountBeginEdit (acc);
            xaccAccountSetType (acc, ACCT_TYPE_EQUITY);
            xaccAccountSetName (acc, name);
            xaccAccountSetDescription (acc, name);
            xaccAccountSetCommodity (acc, currency);
            gnc_account_append_child (closing->equity, acc);
            xaccAccountCommitEdit (acc);
        }
        Transaction *txn = xaccMallocTransaction (cbw->book);
        xaccTransBeginEdit (txn);
        xaccTransSetDateEnteredSecs (txn, gnc_time (NULL));
        xaccTransSetDatePostedSecsNormalized (txn, cbw->close_date);
        xaccTransSetDescription (txn, cbw->desc);
        xaccTransSetCurrency (txn, currency);
        xaccTransSetIsClosingTxn (txn, TRUE);
        for (guint i = 0; i < group->splits->len; i++)
        {
            struct ClosingSplit split = g_array_index (group->splits, struct ClosingSplit, i);
            add_closing_split (txn, split.account, gnc_numeric_neg (split.balance));
        }
        add_closing_split (txn, acc, group->total);
        xaccTransCommitEdit (txn);
    }
}

static gboolean
close_accounts (struct CloseBookWindow *cbw, Account *income, Account *expense)
{
    time64 end = gnc_time64_get_day_end (cbw->close_date);
    struct ClosingAccounts plans[] = {{income, ACCT_TYPE_INCOME, end, NULL},
                                      {expense, ACCT_TYPE_EXPENSE, end, NULL}};
    gboolean valid = TRUE;
    for (guint i = 0; i < G_N_ELEMENTS (plans); i++)
    {
        plans[i].groups = g_hash_table_new_full (g_direct_hash, g_direct_equal, NULL, free_closing_group);
        gnc_account_foreach_descendant (gnc_book_get_root_account (cbw->book),
                                        collect_closing_balance, &plans[i]);
        if (!validate_closing (&plans[i], GTK_WINDOW (cbw->dialog)))
        {
            valid = FALSE;
            break;
        }
    }
    if (valid)
    {
        gnc_suspend_gui_refresh ();
        for (guint i = 0; i < G_N_ELEMENTS (plans); i++)
            post_closing (cbw, &plans[i]);
        gnc_resume_gui_refresh ();
    }
    for (guint i = 0; i < G_N_ELEMENTS (plans); i++)
        if (plans[i].groups)
            g_hash_table_unref (plans[i].groups);
    return valid;
}

static void close_handler(gpointer data)
{
    GtkWidget *dialog = data;

    gtk_widget_destroy(dialog);
}

static void destroy_cb(GObject *object, gpointer data)
{
    struct CloseBookWindow *cbw;

    cbw = g_object_get_data(G_OBJECT(object), "CloseBookWindow");

    if (cbw->component_manager_id)
    {
        gnc_unregister_gui_component(cbw->component_manager_id);
        cbw->component_manager_id = 0;
    }
}


void
gnc_book_close_response_cb(GtkDialog *dialog, gint response, GtkDialog *unused)
{
    struct CloseBookWindow* cbw;
    Account* income_acct;
    Account* expense_acct;

    ENTER("dialog %p, response %d, unused %p", dialog, response, unused);

    g_return_if_fail(dialog);

    cbw = g_object_get_data(G_OBJECT(dialog), "CloseBookWindow");
    g_return_if_fail(cbw);

    switch (response)
    {
    case GTK_RESPONSE_HELP:
        gnc_gnome_help (GTK_WINDOW(dialog), DF_MANUAL, DL_CLOSE_BOOK);
        break;
    case GTK_RESPONSE_OK:
        cbw->close_date = gnc_date_edit_get_date(GNC_DATE_EDIT(cbw->close_date_widget));
        cbw->desc = gtk_entry_get_text(GTK_ENTRY(cbw->desc_widget));

        income_acct = gnc_account_sel_get_account(GNC_ACCOUNT_SEL(cbw->income_acct_widget));
        expense_acct = gnc_account_sel_get_account(GNC_ACCOUNT_SEL(cbw->expense_acct_widget));

        if (!income_acct)
        {
            gnc_error_dialog(GTK_WINDOW (cbw->dialog), "%s",
                             _("Please select an Equity account to hold the total Period Income."));
            break;
        }

        if (!expense_acct)
        {
            gnc_error_dialog(GTK_WINDOW (cbw->dialog), "%s",
                             _("Please select an Equity account to hold the total Period Expense."));
            break;
        }

        if (!close_accounts (cbw, income_acct, expense_acct))
            break;

        /* FALL THROUGH */
    default:
        gtk_widget_destroy(GTK_WIDGET(dialog));
        break;
    }
    LEAVE("");
}

void gnc_ui_close_book (QofBook* book, GtkWindow *parent)
{
    struct CloseBookWindow *cbw;
    GtkBuilder* builder;
    GtkWidget* box;
    GList* equity_list = NULL;

    g_return_if_fail(book);

    cbw = g_new0(struct CloseBookWindow, 1);
    g_return_if_fail(cbw);
    cbw->book = book;

    /* Open the dialog */
    builder = gtk_builder_new();
    gnc_builder_add_from_file (builder, "dialog-book-close.glade", "close_book_dialog");
    cbw->dialog = GTK_WIDGET(gtk_builder_get_object (builder,  "close_book_dialog"));

    // Set the name for this dialog so it can be easily manipulated with css
    gtk_widget_set_name (GTK_WIDGET(cbw->dialog), "gnc-id-book-close");

    /* parent */
    if (parent != NULL)
        gtk_window_set_transient_for (GTK_WINDOW(cbw->dialog), GTK_WINDOW(parent));

    PINFO("Closed Book Window is %p, Dialog is %p", cbw, cbw->dialog);

    /* close date */
    box = GTK_WIDGET(gtk_builder_get_object (builder,  "date_box"));
    cbw->close_date_widget = gnc_date_edit_new(gnc_time (NULL), FALSE, FALSE);
    gtk_box_pack_start(GTK_BOX(box), cbw->close_date_widget, TRUE, TRUE, 0);

    /* income acct */
    equity_list = g_list_prepend(equity_list, GINT_TO_POINTER(ACCT_TYPE_EQUITY));
    box = GTK_WIDGET(gtk_builder_get_object (builder, "income_acct_box"));
    cbw->income_acct_widget = gnc_account_sel_new();
    gnc_account_sel_set_acct_filters(GNC_ACCOUNT_SEL(cbw->income_acct_widget),
                                     equity_list, NULL);
    gnc_account_sel_set_new_account_ability(GNC_ACCOUNT_SEL(cbw->income_acct_widget), TRUE);
    gtk_box_pack_start(GTK_BOX(box), cbw->income_acct_widget, TRUE, TRUE, 0);

    /* expense acct */
    box = GTK_WIDGET(gtk_builder_get_object (builder, "expense_acct_box"));
    cbw->expense_acct_widget = gnc_account_sel_new();
    gnc_account_sel_set_acct_filters(GNC_ACCOUNT_SEL(cbw->expense_acct_widget),
                                     equity_list, NULL);
    gnc_account_sel_set_new_account_ability(GNC_ACCOUNT_SEL(cbw->expense_acct_widget), TRUE);
    gtk_box_pack_start(GTK_BOX(box), cbw->expense_acct_widget, TRUE, TRUE, 0);

    /* desc */
    cbw->desc_widget = GTK_WIDGET(gtk_builder_get_object (builder, "desc_entry"));

    /* Autoconnect signals */
    gtk_builder_connect_signals_full (builder, gnc_builder_connect_full_func, cbw->dialog);

    /* Register dialog with component manager */
    cbw->component_manager_id =
        gnc_register_gui_component(DIALOG_BOOK_CLOSE_CM_CLASS, NULL, close_handler,
                                   cbw->dialog);
    gnc_gui_component_set_session(cbw->component_manager_id,
                                  gnc_get_current_session());
    g_signal_connect(cbw->dialog, "destroy", G_CALLBACK(destroy_cb), NULL);

    /* Clean up the data structure when the dialog is destroyed */
    g_object_set_data_full(G_OBJECT(cbw->dialog), "CloseBookWindow", cbw, g_free);

    g_object_unref(G_OBJECT(builder));

    /* Run the dialog */
    gtk_widget_show_all(cbw->dialog);

    g_list_free(equity_list);
}

