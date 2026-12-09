/********************************************************************\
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
/** @addtogroup Import_Export
    @{ */
/** @internal
    @file gnc-log-replay.c
    @brief .log file replay code
    @author Copyright (c) 2003 Benoit Grégoire <bock@step.polymtl.ca>
*/
#include <config.h>

#include <gtk/gtk.h>
#include <glib/gi18n.h>
#include <glib/gstdio.h>
#include <string.h>
#include <sys/time.h>
#include <errno.h>
#include <boost/algorithm/string.hpp>
#include <set>
#include <vector>

#include "Account.h"
#include "Transaction.h"
#include "TransactionP.hpp"
#include "TransLog.h"
#include "Scrub.h"
#include "gnc-log-replay.h"
#include "gnc-file.h"
#include "qof.h"
#include "qofinstance-p.h"
#include "gnc-ui-util.h"
#include "gnc-gui-query.h"

#define GNC_PREFS_GROUP "dialogs.log-replay"

/* NW: If you want a new log_module, just define
a unique string either in gnc-engine.h or
locally.*/
static QofLogModule log_module = GNC_MOD_IMPORT;

namespace
{
enum Column
{
    Action, TransGuid, SplitGuid, TimeNow, DateEntered, DatePosted, AccountGuid, AccountName,
    Number, Description, Notes, Memo, SplitAction, Reconciled, Amount, Value, DateReconciled,
    Currency
};

struct Row
{
    std::vector<std::string> fields;
    GncGUID split_guid{};
    Account* account{};
    gnc_numeric amount{}, value{};
};

bool read_line(FILE* file, std::string& line)
{
    char buffer[2048];
    line.clear();
    while (fgets(buffer, sizeof(buffer), file))
    {
        line += buffer;
        if (!line.empty() && line.back() == '\n')
        {
            line.pop_back();
            if (!line.empty() && line.back() == '\r') line.pop_back();
            return true;
        }
    }
    return !ferror(file) && !line.empty();
}

// A C record is the complete set of splits after the edit. Validate it before
// touching the book so an interrupted journal can't create half a transaction.
const char* replay_record(FILE* file, bool has_currency, QofBook* book)
{
    std::vector<Row> rows;
    std::string line;
    while (read_line(file, line) && line != "===== END")
    {
        auto& row = rows.emplace_back();
        boost::split(row.fields, line, boost::is_any_of("\t"));
        if (row.fields.size() != (has_currency ? Currency + 1u : Currency))
            return _("Unexpected number of fields in a transaction.");
    }
    if (line != "===== END")
        return _("The log ends before the transaction is complete.");
    if (rows.empty()) return nullptr; // Begin edit on a new transaction.

    const auto& first = rows.front().fields;
    GncGUID trans_guid;
    if (!string_to_guid(first[TransGuid].c_str(), &trans_guid))
        return _("Invalid transaction identifier.");
    for (const auto& row : rows)
        if (row.fields[TransGuid] != first[TransGuid] || row.fields[Action] != first[Action])
            return _("The log record contains different transactions or actions.");

    if (first[Action] == "B" || first[Action] == "R")
        return nullptr;
    auto trans = xaccTransLookup(&trans_guid, book);
    if (first[Action] == "D")
    {
        if (trans)
        {
            xaccTransClearReadOnly(trans);
            xaccTransDestroy(trans);
        }
        return nullptr;
    }
    if (first[Action] != "C") return _("Unknown transaction action.");

    auto currency = has_currency
        ? gnc_commodity_table_lookup_unique(gnc_commodity_table_get_table(book), first[Currency].c_str())
        : (trans ? xaccTransGetCurrency(trans) : nullptr);
    if (has_currency && !currency)
        return _("The transaction currency is missing from the book or log.");

    std::set<std::string> split_ids;
    const bool infer_currency = !has_currency && !currency;
    for (auto& row : rows)
    {
        const auto& f = row.fields;
        GncGUID account_guid;
        if (!string_to_guid(f[SplitGuid].c_str(), &row.split_guid) ||
            !split_ids.insert(f[SplitGuid]).second ||
            !string_to_guid(f[AccountGuid].c_str(), &account_guid) ||
            !(row.account = xaccAccountLookup(&account_guid, book)))
            return _("Invalid split or missing account.");
        if (has_currency && f[Currency] != first[Currency])
            return _("Conflicting transaction currencies.");
        row.amount = gnc_numeric_from_string(f[Amount].c_str());
        row.value = gnc_numeric_from_string(f[Value].c_str());
        if (gnc_numeric_check(row.amount) || gnc_numeric_check(row.value))
            return _("Invalid split amount or value.");
        if (infer_currency)
        {
            auto commodity = xaccAccountGetCommodity(row.account);
            if (!gnc_commodity_is_currency(commodity) || (currency && currency != commodity) ||
                !gnc_numeric_equal(row.amount, row.value))
                return _("This older log does not identify the currency of the new transaction.");
            currency = commodity;
        }
        else if (!has_currency && currency == xaccAccountGetCommodity(row.account) &&
                 !gnc_numeric_equal(row.amount, row.value))
            return _("The amounts in this older log are inconsistent with the saved currency.");
    }

    if (!trans)
    {
        trans = xaccMallocTransaction(book);
        xaccTransBeginEdit(trans);
        qof_instance_set_guid(QOF_INSTANCE(trans), &trans_guid);
    }
    else
        xaccTransBeginEdit(trans);
    g_autofree char* read_only = g_strdup(xaccTransGetReadOnly(trans));
    if (read_only) xaccTransClearReadOnly(trans);
    xaccTransSetCurrency(trans, currency);
    if (!first[DateEntered].empty())
        xaccTransSetDateEnteredSecs(trans, gnc_iso8601_to_time64_gmt(first[DateEntered].c_str()));
    if (!first[DatePosted].empty())
        xaccTransSetDatePostedSecs(trans, gnc_iso8601_to_time64_gmt(first[DatePosted].c_str()));
    xaccTransSetNum(trans, first[Number].c_str());
    xaccTransSetDescription(trans, first[Description].c_str());
    xaccTransSetNotes(trans, first[Notes].c_str());

    std::set<Split*> removed;
    for (auto node = xaccTransGetSplitList(trans); node; node = node->next)
        removed.insert(GNC_SPLIT(node->data));
    for (const auto& row : rows)
    {
        auto split = xaccSplitLookup(&row.split_guid, book);
        if (!split)
        {
            split = xaccMallocSplit(book);
            xaccSplitSetGUID(split, &row.split_guid);
        }
        removed.erase(split);
        xaccSplitSetParent(split, trans);
        xaccSplitSetAccount(split, row.account);
        const auto& f = row.fields;
        xaccSplitSetMemo(split, f[Memo].c_str());
        xaccSplitSetAction(split, f[SplitAction].c_str());
        if (!f[DateReconciled].empty())
            xaccSplitSetDateReconciledSecs(split, gnc_iso8601_to_time64_gmt(f[DateReconciled].c_str()));
        if (!f[Reconciled].empty()) xaccSplitSetReconcile(split, f[Reconciled].front());
        xaccSplitSetAmount(split, row.amount);
        xaccSplitSetValue(split, row.value);
    }
    for (auto split : removed) xaccSplitDestroy(split);
    if (read_only) xaccTransSetReadOnly(trans, read_only);
    xaccTransCommitEdit(trans);
    return nullptr;
}
}

const char* gnc_replay_log(FILE* file, QofBook* book)
{
    std::string line;
    if (!read_line(file, line) || (line != GNC_TRANS_LOG_HEADER && line != GNC_TRANS_LOG_LEGACY_HEADER))
        return _("The log file is empty or its header is not recognized.");

    bool has_currency = line == GNC_TRANS_LOG_HEADER;
    while (read_line(file, line))
    {
        // Reopening the journal may append another header.
        if (line == GNC_TRANS_LOG_HEADER || line == GNC_TRANS_LOG_LEGACY_HEADER)
            has_currency = line == GNC_TRANS_LOG_HEADER;
        else if (line == "===== START")
        {
            if (auto error = replay_record(file, has_currency, book))
                return error;
        }
    }
    return ferror(file) ? _("Could not read the log file.") : nullptr;
}

void gnc_file_log_replay (GtkWindow *parent)
{
    char *selected_filename;
    char *default_dir;
    GtkFileFilter *filter;
    FILE *log_file;
    // qof_log_set_level(GNC_MOD_IMPORT, QOF_LOG_DEBUG);
    ENTER(" ");

    /* Don't log the log replay. This would only result in redundant logs */
    xaccLogDisable();

    default_dir = gnc_get_default_directory(GNC_PREFS_GROUP);

    filter = gtk_file_filter_new();
    gtk_file_filter_set_name(filter, "*.log");
    gtk_file_filter_add_pattern(filter, "*.[Ll][Oo][Gg]");
    selected_filename = gnc_file_dialog(parent,
                                        _("Select a .log file to replay"),
                                        g_list_prepend(NULL, filter),
                                        default_dir,
                                        GNC_FILE_DIALOG_OPEN);
    g_free(default_dir);

    if (selected_filename != NULL)
    {
        /* Remember the directory as the default. */
        default_dir = g_path_get_dirname(selected_filename);
        gnc_set_default_directory(GNC_PREFS_GROUP, default_dir);
        g_free(default_dir);

        /*strncpy(file,selected_filename, 255);*/
        DEBUG("Filename found: %s", selected_filename);
        if (xaccFileIsCurrentLog(selected_filename))
        {
            g_warning("Cannot open the current log file: %s", selected_filename);
            gnc_error_dialog(NULL,
                             /* Translators: %s is the file name. */
                             _("Cannot open the current log file: %s"),
                             selected_filename);
        }
        else
        {
            DEBUG("Opening selected file");
            log_file = g_fopen(selected_filename, "r");
            if (!log_file || ferror(log_file) != 0)
            {
                int err = errno;
                perror("File open failed");
                /* Translators: First argument is the filename,
                 * second argument is the error.
                 */
                gnc_error_dialog(NULL,
                                 _("Failed to open log file: %s: %s"),
                                 selected_filename,
                                 strerror(err));
            }
            else
            {
                if (auto error = gnc_replay_log(log_file, gnc_get_current_book()))
                    gnc_error_dialog(parent, _("Replay stopped. %s"), error);
                fclose(log_file);
            }
        }
        g_free(selected_filename);
    }
    /* Start logging again */
    xaccLogEnable();

    LEAVE("");
}


/** @} */
