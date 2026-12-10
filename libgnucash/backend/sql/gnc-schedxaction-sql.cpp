/********************************************************************
 * gnc-schedxaction-sql.c: load and save data to SQL                *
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
/** @file gnc-schedxaction-sql.c
 *  @brief load and save data to SQL
 *  @author Copyright (c) 2006-2008 Phil Longstaff <plongstaff@rogers.com>
 *
 * This file implements the top-level QofBackend API for saving/
 * restoring data to/from an SQL db
 */
#include <glib.h>

#include <config.h>

#include "qof.h"
#include "SchedXaction.h"
#include "SX-book.h"
#include "Recurrence.h"

#ifdef S_SPLINT_S
#include "splint-defs.h"
#endif

#include "gnc-sql-connection.hpp"
#include "gnc-sql-backend.hpp"
#include "gnc-sql-object-backend.hpp"
#include "gnc-sql-column-table-entry.hpp"
#include "gnc-schedxaction-sql.h"
#include "gnc-slots-sql.h"
#include "gnc-recurrence-sql.h"
#include "gnc-transaction-sql.h"


#define SCHEDXACTION_TABLE "schedxactions"
#define TABLE_VERSION 1

G_GNUC_UNUSED static QofLogModule log_module = G_LOG_DOMAIN;

#define SX_MAX_NAME_LEN 2048

static const EntryVec col_table
({
    gnc_sql_make_table_entry<CT_GUID>("guid", 0, COL_NNUL | COL_PKEY, "guid"),
    gnc_sql_make_table_entry<CT_STRING>("name", SX_MAX_NAME_LEN, 0, "name"),
    gnc_sql_make_table_entry<CT_BOOLEAN>("enabled", 0, COL_NNUL, "enabled"),
    gnc_sql_make_table_entry<CT_GDATE>("start_date", 0, 0, "start-date"),
    gnc_sql_make_table_entry<CT_GDATE>("end_date", 0, 0, "end-date"),
    gnc_sql_make_table_entry<CT_GDATE>(
        "last_occur", 0, 0, "last-occurance-date"),
    gnc_sql_make_table_entry<CT_INT>(
        "num_occur", 0, COL_NNUL, "num-occurance"),
    gnc_sql_make_table_entry<CT_INT>("rem_occur", 0, COL_NNUL, "rem-occurance"),
    gnc_sql_make_table_entry<CT_BOOLEAN>(
        "auto_create", 0, COL_NNUL, "auto-create"),
    gnc_sql_make_table_entry<CT_BOOLEAN>(
        "auto_notify", 0, COL_NNUL, "auto-create-notify"),
    gnc_sql_make_table_entry<CT_INT>(
        "adv_creation", 0, COL_NNUL, "advance-creation-days"),
    gnc_sql_make_table_entry<CT_INT>(
        "adv_notify", 0, COL_NNUL, "advance-reminder-days"),
    gnc_sql_make_table_entry<CT_INT>(
        "instance_count", 0, COL_NNUL, "instance-count"),
    gnc_sql_make_table_entry<CT_ACCOUNTREF>(
        "template_act_guid", 0, COL_NNUL, "template-account"),
});

GncSqlSchedXactionBackend::GncSqlSchedXactionBackend() :
    GncSqlObjectBackend(TABLE_VERSION, GNC_ID_SCHEDXACTION,
                        SCHEDXACTION_TABLE, col_table) {}

static constexpr auto deferred_table = "sx_deferred_instances";
static const EntryVec deferred_columns
({
    gnc_sql_make_table_entry<CT_INT>("id", 0, COL_PKEY | COL_NNUL | COL_AUTOINC),
    gnc_sql_make_table_entry<CT_GUID>("sx_guid", 0, COL_NNUL),
    gnc_sql_make_table_entry<CT_INT>("last_julian", 0, COL_NNUL),
    gnc_sql_make_table_entry<CT_INT>("remaining", 0, COL_NNUL),
    gnc_sql_make_table_entry<CT_INT>("instance_count", 0, COL_NNUL),
});

void
GncSqlSchedXactionBackend::create_tables(GncSqlBackend* be)
{
    GncSqlObjectBackend::create_tables(be);
    if (!be->get_table_version(deferred_table))
        be->create_table(deferred_table, 1, deferred_columns);
}

static bool
save_deferred(GncSqlBackend* be, SchedXaction* sx, E_DB_OPERATION op)
{
    char guid[GUID_ENCODING_LENGTH + 1];
    guid_to_string_buff(qof_instance_get_guid(&sx->inst), guid);
    auto execute = [be](const std::string& sql) {
        auto stmt = be->create_statement_from_sql(sql);
        return stmt && be->execute_nonselect_statement(stmt) >= 0;
    };
    if (op != OP_DB_INSERT &&
        !execute(std::string("DELETE FROM ") + deferred_table + " WHERE sx_guid='" + guid + "'"))
        return false;
    if (op == OP_DB_DELETE) return true;
    for (auto node = sx->deferredList; node; node = node->next)
    {
        auto state = static_cast<SXTmpStateData*>(node->data);
        auto day = g_date_valid(&state->last_date) ? g_date_get_julian(&state->last_date) : 0;
        if (!execute(std::string("INSERT INTO ") + deferred_table +
                     " (sx_guid,last_julian,remaining,instance_count) VALUES ('" +
                     guid + "'," + std::to_string(day) + "," + std::to_string(state->num_occur_rem) +
                     "," + std::to_string(state->num_inst) + ")"))
            return false;
    }
    return true;
}

/* ================================================================= */
static  SchedXaction*
load_single_sx (GncSqlBackend* sql_be, GncSqlRow& row)
{
    const GncGUID* guid;
    SchedXaction* pSx;
    GList* schedule;

    g_return_val_if_fail (sql_be != NULL, NULL);

    guid = gnc_sql_load_guid (sql_be, row);
    g_assert (guid != NULL);
    pSx = xaccSchedXactionMalloc (sql_be->book());

    gnc_sx_begin_edit (pSx);
    gnc_sql_load_object (sql_be, row, GNC_SX_ID, pSx, col_table);
    schedule = gnc_sql_recurrence_load_list (sql_be, guid);
    gnc_sx_set_schedule (pSx, schedule);
    gnc_sx_commit_edit (pSx);
    gnc_sql_transaction_load_tx_for_account (sql_be, pSx->template_acct);

    return pSx;
}

/* Because SchedXaction doesn't define a lookup function: */
static inline SchedXaction*
gnc_sx_lookup (const GncGUID *guid, const QofBook *book)
{
     QOF_BOOK_RETURN_ENTITY(book, guid, GNC_ID_SCHEDXACTION, SchedXaction);
}

void
GncSqlSchedXactionBackend::load_all (GncSqlBackend* sql_be)
{
    g_return_if_fail (sql_be != NULL);

    std::string sql("SELECT * FROM " SCHEDXACTION_TABLE);
    auto stmt = sql_be->create_statement_from_sql(sql);
    if (stmt == nullptr) return;
    auto result = sql_be->execute_select_statement(stmt);
    SchedXactions* sxes;
    sxes = gnc_book_get_schedxactions (sql_be->book());

    for (auto row : *result)
    {
        SchedXaction* sx;

        sx = load_single_sx (sql_be, row);
        if (sx != nullptr)
            gnc_sxes_add_sx (sxes, sx);
    }
    std::string pkey(col_table[0]->name());
    sql = "SELECT DISTINCT ";
    sql += pkey + " FROM " SCHEDXACTION_TABLE;
    gnc_sql_slots_load_for_sql_subquery (sql_be, sql,
					 (BookLookupFn)gnc_sx_lookup);

    // Older, read-only books can lack the deferred-instance table.
    if (!sql_be->get_table_version(deferred_table)) return;
    auto deferred_stmt = sql_be->create_statement_from_sql(
        std::string("SELECT * FROM ") + deferred_table + " ORDER BY id");
    if (!deferred_stmt) return;
    auto deferred = sql_be->execute_select_statement(deferred_stmt);
    if (!deferred) return;
    GDate last_supported_day{};
    g_date_set_dmy(&last_supported_day, 31, G_DATE_DECEMBER, G_MAXUINT16);
    const auto max_day = g_date_get_julian(&last_supported_day);
    for (auto row : *deferred)
    {
        auto guid_text = row.get_string_at_col("sx_guid");
        auto day = row.get_int_at_col("last_julian");
        auto remaining = row.get_int_at_col("remaining");
        auto count = row.get_int_at_col("instance_count");
        GncGUID guid;
        SchedXaction* sx;
        if (!guid_text || !string_to_guid(guid_text->c_str(), &guid) ||
            !(sx = gnc_sx_lookup(&guid, sql_be->book())) || !day || !remaining || !count ||
            *day < 0 || *day > max_day || *remaining < G_MININT || *remaining > G_MAXINT ||
            *count < G_MININT || *count > G_MAXINT)
        {
            sql_be->set_error(ERR_BACKEND_DATA_CORRUPT);
            return;
        }
        auto state = g_new0(SXTmpStateData, 1);
        if (*day) g_date_set_julian(&state->last_date, *day);
        state->num_occur_rem = *remaining;
        state->num_inst = *count;
        sx->deferredList = g_list_append(sx->deferredList, state);
    }
}


/* ================================================================= */
bool
GncSqlSchedXactionBackend::commit (GncSqlBackend* sql_be, QofInstance* inst)
{
    SchedXaction* pSx;
    const GncGUID* guid;
    E_DB_OPERATION op;
    gboolean is_infant;
    gboolean is_ok;

    g_return_val_if_fail (sql_be != NULL, FALSE);
    g_return_val_if_fail (inst != NULL, FALSE);
    g_return_val_if_fail (GNC_IS_SX (inst), FALSE);

    pSx = GNC_SX (inst);

    is_infant = qof_instance_get_infant (inst);
    if (qof_instance_get_destroying (inst))
    {
        op = OP_DB_DELETE;
    }
    else if (sql_be->pristine() || is_infant)
    {
        op = OP_DB_INSERT;
    }
    else
    {
        op = OP_DB_UPDATE;
    }
    is_ok = sql_be->do_db_operation(op, SCHEDXACTION_TABLE, GNC_SX_ID, pSx,
                                    col_table);
    guid = qof_instance_get_guid (inst);
    if (op == OP_DB_INSERT || op == OP_DB_UPDATE)
    {
        gnc_sql_recurrence_save_list (sql_be, guid, gnc_sx_get_schedule (pSx));
    }
    else
    {
        gnc_sql_recurrence_delete (sql_be, guid);
    }

    if (is_ok) is_ok = save_deferred(sql_be, pSx, op);
    if (is_ok)
    {
        // Now, commit any slots
        if (op == OP_DB_INSERT || op == OP_DB_UPDATE)
        {
            is_ok = gnc_sql_slots_save (sql_be, guid, is_infant, inst);
        }
        else
        {
            is_ok = gnc_sql_slots_delete (sql_be, guid);
        }
    }

    return is_ok;
}

/* ========================== END OF FILE ===================== */
