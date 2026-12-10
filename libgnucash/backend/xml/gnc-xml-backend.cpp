/********************************************************************
 * gnc-xml-backend.cpp: Implement XML file backend.                 *
 * Copyright 2016 John Ralls <jralls@ceridwen.us>                   *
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
#include <glib.h>
#include <glib/gstdio.h>

#include <config.h>
#include <platform.h>
#if PLATFORM(WINDOWS)
#include <windows.h>
#include <io.h>
#else
#include <sys/file.h>
#endif
#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <regex.h>
#if COMPILER(MSVC)
# define g_fopen fopen
#endif

#include <gnc-engine.h> //for GNC_MOD_BACKEND
#include <gnc-uri-utils.h>
#include <TransLog.h>
#include <gnc-prefs.h>

#include <sstream>

#include "gnc-xml-backend.hpp"
#include "gnc-backend-xml.h"
#include "io-gncxml-v2.h"
#include "io-gncxml.h"

#define XML_URI_PREFIX "xml://"
#define FILE_URI_PREFIX "file://"
static QofLogModule log_module = GNC_MOD_BACKEND;

#include "../gnc-file-lock.hpp"
#ifdef HAVE_SQLITE_CONVERSION_GUARD
#include <sqlite3.h>
#endif

namespace
{
// Keep the original database reserved until the XML replacement is published.
class SqliteReplacementGuard
{
public:
    bool acquire(const std::string& path)
    {
        if (!has_sqlite_header(path.c_str()))
            return true;
#ifdef HAVE_SQLITE_CONVERSION_GUARD
        if (sqlite3_open_v2(path.c_str(), &m_db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK ||
            sqlite3_exec(m_db, "BEGIN EXCLUSIVE", nullptr, nullptr, nullptr) != SQLITE_OK)
            return false;
        // A file backup cannot include committed pages still in a separate WAL.
        GStatBuf wal{};
        if (g_stat((path + "-wal").c_str(), &wal) == 0 && wal.st_size != 0)
            return false;
        auto first_row = [this](const char* sql) {
            sqlite3_stmt* stmt = nullptr;
            int rc = sqlite3_prepare_v2(m_db, sql, -1, &stmt, nullptr);
            if (rc == SQLITE_OK) rc = sqlite3_step(stmt);
            sqlite3_finalize(stmt);
            return rc;
        };
        auto table = first_row("SELECT 1 FROM sqlite_master WHERE name='gnclock' COLLATE NOCASE");
        return table == SQLITE_DONE ||
               (table == SQLITE_ROW && first_row("SELECT 1 FROM gnclock LIMIT 1") == SQLITE_DONE);
#else
        return false;
#endif
    }
#ifdef HAVE_SQLITE_CONVERSION_GUARD
    ~SqliteReplacementGuard() { sqlite3_close(m_db); }
private:
    sqlite3* m_db{nullptr};
#endif
};
}

bool
GncXmlBackend::owns_file_lock() const
{
    gchar* contents = nullptr;
    gsize length = 0;
    bool matches = !m_lock_token.empty() &&
        g_file_get_contents(m_lockfile.c_str(), &contents, &length, nullptr) &&
        length == m_lock_token.size() && m_lock_token == contents;
    g_free(contents);
    return matches;
}

GncXmlBackend::~GncXmlBackend()
{
    session_end();
};

bool
GncXmlBackend::check_path (const char* fullpath, bool create)
{
    GStatBuf statbuf;
    char* dirname = g_path_get_dirname (fullpath);
    /* Again check whether the directory can be accessed */
    auto rc = g_stat (dirname, &statbuf);
    if (rc != 0
#if COMPILER(MSVC)
        || (statbuf.st_mode & _S_IFDIR) == 0
#else
        || !S_ISDIR (statbuf.st_mode)
#endif
        )
    {
        /* Error on stat or if it isn't a directory means we
           cannot find this filename */
        set_error(ERR_FILEIO_FILE_NOT_FOUND);
        std::string msg {"Couldn't find directory for "};
        set_message(msg + fullpath);
        PWARN ("Couldn't find directory for %s", fullpath);
        g_free(dirname);
        return false;
    }

    /* Now check whether we can g_stat the file itself */
    rc = g_stat (fullpath, &statbuf);
    if ((rc != 0) && (!create))
    {
        /* Error on stat means the file doesn't exist */
        set_error(ERR_FILEIO_FILE_NOT_FOUND);
        std::string msg {"Couldn't find "};
        set_message(msg + fullpath);
        PWARN ("Couldn't find %s", fullpath);
        g_free(dirname);
        return false;
    }
    if (rc == 0
#if COMPILER(MSVC)
        && (statbuf.st_mode & _S_IFDIR) != 0
#else
        && S_ISDIR (statbuf.st_mode)
#endif
        )
    {
        set_error(ERR_FILEIO_UNKNOWN_FILE_TYPE);
        std::string msg {"Path "};
        msg += fullpath;
        set_message(msg +  " is a directory");
        PWARN ("Path %s is a directory", fullpath);
        g_free(dirname);
        return false;
    }
    g_free(dirname);
    return true;
}

void
GncXmlBackend::session_begin(QofSession* session, const char* new_uri,
                      SessionOpenMode mode)
{
    /* Make sure the directory is there */
    auto path_str = gnc_uri_get_path (new_uri);
    m_fullpath = path_str;
    g_free (path_str);

    if (m_fullpath.empty())
    {
        set_error(ERR_FILEIO_FILE_NOT_FOUND);
        set_message("No path specified");
        return;
    }
    if (mode == SESSION_NEW_STORE && save_may_clobber_data())
    {
        set_error(ERR_BACKEND_STORE_EXISTS);
        PWARN ("Might clobber, no force");
        return;
    }

    if (!check_path(m_fullpath.c_str(),
                    mode == SESSION_NEW_STORE || mode == SESSION_NEW_OVERWRITE))
        return;

    auto dirname = g_path_get_dirname (m_fullpath.c_str());
    m_dirname = dirname;
    g_free (dirname);



    /* ---------------------------------------------------- */
    /* We should now have a fully resolved path name.
     * Let's start logging */
    xaccLogSetBaseName (m_fullpath.c_str());
    PINFO ("logpath=%s", m_fullpath.empty() ? "(null)" : m_fullpath.c_str());

    m_read_only = mode == SESSION_READ_ONLY;
    if (m_read_only)
        return; // Read-only, don't care about locks.

    /* Set the lock file */
    m_lockfile = m_fullpath + ".LCK";
    get_file_lock(mode);
}

void
GncXmlBackend::session_end()
{
    if (!m_linkfile.empty())
        g_unlink(m_linkfile.c_str());

    if (!m_lock_token.empty())
    {
        XmlLockGuard guard(open_xml_lock(m_lockfile));
        if (guard.locked && owns_file_lock())
            g_unlink(m_lockfile.c_str());
    }
    m_lock_token.clear();
    m_dirname.clear();
    m_fullpath.clear();
    m_lockfile.clear();
    m_linkfile.clear();
}

static QofBookFileType
determine_file_type (const std::string& path)
{
    gboolean with_encoding;
    QofBookFileType v2type;

    v2type = gnc_is_xml_data_file_v2 (path.c_str(), &with_encoding);
    if (v2type == GNC_BOOK_XML2_FILE)
    {
        if (with_encoding)
        {
            return GNC_BOOK_XML2_FILE;
        }
        else
        {
            return GNC_BOOK_XML2_FILE_NO_ENCODING;
        }
    }
    else if (v2type == GNC_BOOK_POST_XML2_0_0_FILE)
    {
        return GNC_BOOK_POST_XML2_0_0_FILE;
    }
    else if (v2type == GNC_BOOK_XML1_FILE)
    {
        return GNC_BOOK_XML1_FILE;
    }
    return GNC_BOOK_NOT_OURS;
}

void
GncXmlBackend::load(QofBook* book, QofBackendLoadType loadType)
{

    QofBackendError error;

    if (loadType != LOAD_TYPE_INITIAL_LOAD) return;

    error = ERR_BACKEND_NO_ERR;
    if (m_book)
        g_object_unref(m_book);
    m_book = QOF_BOOK(g_object_ref(book));

    int rc;
    switch (determine_file_type (m_fullpath))
    {
    case GNC_BOOK_XML2_FILE:
        rc = qof_session_load_from_xml_file_v2 (this, book,
                                                     GNC_BOOK_XML2_FILE);
        if (rc == FALSE)
        {
            PWARN ("Syntax error in Xml File %s", m_fullpath.c_str());
            error = ERR_FILEIO_PARSE_ERROR;
        }
        break;

    case GNC_BOOK_XML2_FILE_NO_ENCODING:
        error = ERR_FILEIO_NO_ENCODING;
        PWARN ("No character encoding in Xml File %s", m_fullpath.c_str());
        break;
    case GNC_BOOK_XML1_FILE:
        rc = qof_session_load_from_xml_file (book, m_fullpath.c_str());
        if (rc == FALSE)
        {
            PWARN ("Syntax error in Xml File %s", m_fullpath.c_str());
            error = ERR_FILEIO_PARSE_ERROR;
        }
        break;
    case GNC_BOOK_POST_XML2_0_0_FILE:
        error = ERR_BACKEND_TOO_NEW;
        PWARN ("Version of Xml file %s is newer than what we can read",
               m_fullpath.c_str());
        break;
    default:
        /* If file type wasn't known, check errno again to give the
        user some more useful feedback for some particular error
        conditions. */
        switch (errno)
        {
        case EACCES: /* No read permission */
            PWARN ("No read permission to file");
            error = ERR_FILEIO_FILE_EACCES;
            break;
        case EISDIR: /* File is a directory - but on this error we don't arrive here */
            PWARN ("Filename is a directory");
            error = ERR_FILEIO_FILE_NOT_FOUND;
            break;
        default:
            PWARN ("File not any known type");
            error = ERR_FILEIO_UNKNOWN_FILE_TYPE;
            break;
        }
        break;
    }

    if (error != ERR_BACKEND_NO_ERR)
    {
        set_error(error);
    }

    if (m_read_only)
        qof_book_mark_readonly(book);

    /* We just got done loading, it can't possibly be dirty !! */
    qof_book_mark_session_saved (book);
}

void
GncXmlBackend::sync(QofBook* book)
{
        /* We make an important assumption here, that we might want to change
     * in the future: when the user says 'save', we really save the one,
     * the only, the current open book, and nothing else. In any case the plans
     * for multiple books have been removed in the meantime and there is just one
     * book, no more.
     */
    if (m_book == nullptr)
        m_book = QOF_BOOK(g_object_ref(book));
    if (book != m_book) return;

    if (m_read_only || qof_book_is_readonly (m_book))
    {
        /* Are we read-only? Don't continue in this case. */
        set_error(ERR_BACKEND_READONLY);
        return;
    }

    XmlLockGuard guard(open_xml_lock(m_lockfile));
    if (!guard.locked || !owns_file_lock())
    {
        set_error(ERR_BACKEND_MODIFIED);
        return;
    }
    SqliteReplacementGuard reservation;
    if (!reservation.acquire(m_fullpath))
    {
        set_error(ERR_BACKEND_LOCKED);
        return;
    }
    if (write_to_file(true))
        remove_old_files();
}

void
GncXmlBackend::commit(QofInstance* instance)
{
    if (qof_instance_is_dirty(instance))
        qof_instance_mark_clean(instance);
}

bool
GncXmlBackend::save_may_clobber_data()
{
    if (m_fullpath.empty())
        return false;
    GStatBuf statbuf;
    auto rc = g_stat (m_fullpath.c_str(), &statbuf);
    return rc == 0;
}

void
GncXmlBackend::export_coa(QofBook* book)
{
    if (m_read_only)
    {
        set_error(ERR_BACKEND_READONLY);
        return;
    }
    XmlLockGuard guard(open_xml_lock(m_lockfile));
    if (!guard.locked || !owns_file_lock())
    {
        set_error(ERR_BACKEND_MODIFIED);
        return;
    }
    SqliteReplacementGuard reservation;
    if (!reservation.acquire(m_fullpath))
    {
        set_error(ERR_BACKEND_LOCKED);
        return;
    }
    auto temporary = m_fullpath + ".tmp-XXXXXX";
    int fd = g_mkstemp(temporary.data());
    if (fd < 0)
    {
        set_error(ERR_FILEIO_WRITE_ERROR);
        set_message(g_strerror(errno));
        return;
    }
    int error = 0;
    auto out = fdopen(fd, "wb");
    if (out)
    {
        errno = 0;
        if (!gnc_book_write_accounts_to_xml_filehandle_v2(this, book, out) || ferror(out))
            error = errno ? errno : EIO;
        if (fclose(out) != 0 && !error)
            error = errno;
    }
    else
    {
        error = errno;
        close(fd);
    }

    GStatBuf original;
    if (!error && g_stat(m_fullpath.c_str(), &original) == 0)
    {
        if (!S_ISREG(original.st_mode))
            error = EINVAL;
        else if (g_chmod(temporary.c_str(), original.st_mode & 0777) != 0)
            error = errno;
    }
    if (!error && g_rename(temporary.c_str(), m_fullpath.c_str()) != 0)
        error = errno;
    if (error)
    {
        g_unlink(temporary.c_str());
        set_error(ERR_FILEIO_WRITE_ERROR);
        set_message(g_strerror(error));
    }
}

bool
GncXmlBackend::write_to_file (bool make_backup)
{
    QofBackendError be_err;

    ENTER (" book=%p file=%s", m_book, m_fullpath.c_str());

    if (m_book && qof_book_is_readonly (m_book))
    {
        /* Are we read-only? Don't continue in this case. */
        set_error(ERR_BACKEND_READONLY);
        LEAVE ("");
        return FALSE;
    }

    /* If the book is 'clean', recently saved, then don't save again. */
    /* XXX this is currently broken due to faulty 'Save As' logic. */
    /* if (FALSE == qof_book_session_not_saved (book)) return FALSE; */


    auto tmp_name = g_new (char, strlen (m_fullpath.c_str()) + 12);
    strcpy (tmp_name, m_fullpath.c_str());
    strcat (tmp_name, ".tmp-XXXXXX");

    /* Clang static analyzer and GNU ld flag mktemp as a security risk, which is
     * theoretically true, but we can't use mkstemp because we need to
     * open the file ourselves because of compression. None of the alternatives
     * is any more secure.
     *
     * Xcode marks mktemp as deprecated
     */
#pragma GCC diagnostic push
#pragma GCC diagnostic warning "-Wdeprecated-declarations"
    if (!mktemp (tmp_name))
#pragma GCC diagnostic pop
    {
        g_free (tmp_name);
        set_error(ERR_BACKEND_MISC);
        set_message("Failed to make temp file");
        LEAVE ("");
        return FALSE;
    }

    if (make_backup)
    {
        if (!backup_file ())
        {
            g_free (tmp_name);
            LEAVE ("");
            return FALSE;
        }
    }

    if (gnc_book_write_to_xml_file_v2 (m_book, tmp_name,
                                       gnc_prefs_get_file_save_compressed ()))
    {
        /* Record the file's permissions before g_unlinking it */
        GStatBuf statbuf;
        auto rc = g_stat (m_fullpath.c_str(), &statbuf);
        if (rc == 0)
        {
            /* We must never chmod the file /dev/null */
            g_assert (g_strcmp0 (tmp_name, "/dev/null") != 0);

            /* Use the permissions from the original data file */
            if (g_chmod (tmp_name, statbuf.st_mode) != 0)
            {
                /* set_error(ERR_BACKEND_PERM); */
                /* set_message("Failed to chmod filename %s", tmp_name ); */
                /* Even if the chmod did fail, the save
                   nevertheless completed successfully. It is
                   therefore wrong to signal the ERR_BACKEND_PERM
                   error here which implies that the saving itself
                   failed. Instead, we simply ignore this. */
                PWARN ("unable to chmod filename %s: %s",
                       tmp_name ? tmp_name : "(null)",
                       g_strerror (errno) ? g_strerror (errno) : "");
#if VFAT_DOESNT_SUCK  /* chmod always fails on vfat/samba fs */
                /* g_free(tmp_name); */
                /* return FALSE; */
#endif
            }
#ifdef HAVE_CHOWN
            /* Don't try to change the owner. Only root can do
               that. */
            if (chown (tmp_name, -1, statbuf.st_gid) != 0)
            {
                /* set_error(ERR_BACKEND_PERM); */
                /* set_message("Failed to chown filename %s", tmp_name ); */
                /* A failed chown doesn't mean that the saving itself
                failed. So don't abort with an error here! */
                PWARN ("unable to chown filename %s: %s",
                       tmp_name ? tmp_name : "(null)",
                       strerror (errno) ? strerror (errno) : "");
#if VFAT_DOESNT_SUCK /* chown always fails on vfat fs */
                /* g_free(tmp_name);
                return FALSE; */
#endif
            }
#endif
        }
        if (g_rename(tmp_name, m_fullpath.c_str()) != 0)
        {
            set_error(ERR_BACKEND_PERM);
            PWARN("Unable to replace %s: %s", m_fullpath.c_str(), g_strerror(errno));
            g_free(tmp_name);
            return FALSE;
        }
        g_free (tmp_name);

        /* Since we successfully saved the book,
         * we should mark it clean. */
        qof_book_mark_session_saved (m_book);
        LEAVE (" successful save of book=%p to file=%s", m_book,
               m_fullpath.c_str());
        return TRUE;
    }
    else
    {
        if (g_unlink (tmp_name) != 0)
        {
            switch (errno)
            {
            case ENOENT:     /* tmp_name doesn't exist?  Assume "RO" error */
            case EACCES:
            case EPERM:
            case ENOSYS:
            case EROFS:
                be_err = ERR_BACKEND_READONLY;
                break;
            default:
                be_err = ERR_BACKEND_MISC;
                break;
            }
            set_error(be_err);
            PWARN ("unable to unlink temp_filename %s: %s",
                   tmp_name ? tmp_name : "(null)",
                   g_strerror (errno) ? g_strerror (errno) : "");
            /* already in an error just flow on through */
        }
        else
        {
            /* Use a generic write error code */
            set_error(ERR_FILEIO_WRITE_ERROR);
            std::string msg{"Unable to write to temp file "};
            set_message(msg + (tmp_name ? tmp_name : "NULL"));
        }
        g_free (tmp_name);
        LEAVE ("");
        return FALSE;
    }
    g_free (tmp_name);
    LEAVE ("");
    return TRUE;
}

bool
gnc_xml_copy_backup (const std::string& orig, const std::string& bkup)
{
    constexpr size_t buf_size = 1024;
    char buf[buf_size];
    int flags = 0;
    ssize_t count_write = 0;
    ssize_t count_read = 0;


#ifdef G_OS_WIN32
    flags = O_BINARY;
#endif

    auto orig_fd = g_open (orig.c_str(), O_RDONLY | flags, 0);
    if (orig_fd == -1)
    {
        return false;
    }
    auto bkup_fd = g_open (bkup.c_str(),
                           O_WRONLY | O_CREAT | O_EXCL | flags, 0600);
    if (bkup_fd == -1)
    {
        const auto error = errno;
        close (orig_fd);
        errno = error;
        return false;
    }

    int error = 0;
    while (!error)
    {
        count_read = read(orig_fd, buf, buf_size);
        if (count_read < 0 && errno == EINTR)
            continue;
        if (count_read <= 0)
        {
            if (count_read < 0) error = errno;
            break;
        }
        for (ssize_t offset = 0; offset < count_read; offset += count_write)
        {
            count_write = write(bkup_fd, buf + offset, count_read - offset);
            if (count_write < 0 && errno == EINTR)
            {
                count_write = 0;
                continue;
            }
            if (count_write <= 0)
            {
                error = count_write < 0 ? errno : EIO;
                break;
            }
        }
    }
    close(orig_fd);
    if (close(bkup_fd) != 0 && !error)
        error = errno;
    if (error)
    {
        g_unlink(bkup.c_str());
        errno = error;
    }
    return !error;
}

static bool
create_backup(const std::string& orig, const std::string& backup)
{
#ifdef HAVE_LINK
    if (link(orig.c_str(), backup.c_str()) == 0)
        return true;
    if (errno != EPERM && errno != ENOSYS
#ifdef EOPNOTSUPP
        && errno != EOPNOTSUPP
#endif
#ifdef ENOTSUP
        && errno != ENOTSUP
#endif
       )
        return false;
#endif
    return gnc_xml_copy_backup(orig, backup);
}

bool
GncXmlBackend::link_or_make_backup(const std::string& base, const std::string& extension)
{
    auto backup = base + extension;
    for (unsigned sequence = 1; !create_backup(m_fullpath, backup); ++sequence)
    {
        if (errno != EEXIST || extension.empty())
        {
            PWARN("unable to make file backup from %s to %s: %s",
                  m_fullpath.c_str(), backup.c_str(), g_strerror(errno));
            set_error(ERR_FILEIO_BACKUP_ERROR);
            return false;
        }
        backup = base + "-" + std::to_string(sequence) + extension;
    }
    return true;
}

void
GncXmlBackend::get_file_lock (SessionOpenMode mode)
{
    int fd = open_xml_lock(m_lockfile, true);
    const bool created = fd >= 0;
    if (!created && errno == EEXIST && mode == SESSION_BREAK_LOCK)
        fd = open_xml_lock(m_lockfile);
    if (fd < 0)
    {
        QofBackendError be_err{ERR_BACKEND_NO_ERR};
        /* oops .. we can't create the lockfile .. */
        switch (errno)
        {
        case EACCES:
            set_message("Unable to create lockfile, make sure that you have write access to the directory.");
            be_err = ERR_BACKEND_READONLY;
            break;

        case EROFS:
            set_message("Unable to create lockfile, data file is on a read-only filesystem.");
            be_err = ERR_BACKEND_READONLY;
            break;
        case ENOSPC:
            set_message("Unable to create lockfile, no space on filesystem.");
            be_err = ERR_BACKEND_READONLY;
            break;
        case EEXIST:
            be_err = ERR_BACKEND_LOCKED;
            break;
        default: 
            PWARN ("Unable to create the lockfile %s: %s",
                   m_lockfile.c_str(), strerror(errno));
            set_message("Lockfile creation failed. Please see the tracefile for details.");
            be_err = ERR_FILEIO_FILE_LOCKERR;
        }
        set_error(be_err);
        m_lockfile.clear();
        return;
    }
    XmlLockGuard guard(fd);
    if (!guard.locked)
    {
        set_error(ERR_BACKEND_LOCKED);
        return;
    }
    // Existing GnuCash locks are empty (legacy) or contain one owner UUID.
    char previous[38]{};
    auto count = read(fd, previous, sizeof(previous) - 1);
    if (count != 0 && (created || count != 36 || !g_uuid_string_is_valid(previous)))
    {
        set_error(ERR_FILEIO_FILE_LOCKERR);
        return;
    }
    if (lseek(fd, 0, SEEK_SET) < 0)
    {
        set_error(ERR_FILEIO_FILE_LOCKERR);
        return;
    }
    auto token = g_uuid_string_random();
    m_lock_token = token;
    g_free(token);
    if (write(fd, m_lock_token.data(), m_lock_token.size()) !=
        static_cast<ssize_t>(m_lock_token.size()))
    {
        if (created) g_unlink(m_lockfile.c_str());
        m_lock_token.clear();
        set_error(ERR_FILEIO_FILE_LOCKERR);
    }
    else if (!owns_file_lock())
    {
        m_lock_token.clear();
        set_error(ERR_BACKEND_LOCKED);
    }
}

bool
GncXmlBackend::backup_file()
{
    GStatBuf statbuf;

    auto datafile = m_fullpath.c_str();

    auto rc = g_stat (datafile, &statbuf);
    if (rc)
        return (errno == ENOENT);

    if (determine_file_type (m_fullpath) == GNC_BOOK_BIN_FILE)
    {
        /* make a more permanent safer backup */
        auto bin_bkup = m_fullpath + "-binfmt.bkup";
        auto bkup_ret = link_or_make_backup (bin_bkup, "");
        if (!bkup_ret)
        {
            return false;
        }
    }

    g_autofree char* timestamp = gnc_date_timestamp();
    return link_or_make_backup(m_fullpath + "." + timestamp, GNC_DATAFILE_EXT);
}

/*
 * Clean up any lock files from prior crashes, and clean up old
 * backup and log files.
 */

void
GncXmlBackend::remove_old_files ()
{
    GStatBuf lockstatbuf, statbuf;

    if (g_stat (m_lockfile.c_str(), &lockstatbuf) != 0)
        return;

    auto dir = g_dir_open (m_dirname.c_str(), 0, NULL);
    if (!dir)
        return;

    const auto policy = gnc_prefs_get_file_retention_policy();
    const auto retention_days = gnc_prefs_get_file_retention_days();
    const auto cutoff = gnc_time(nullptr) - static_cast<time64>(retention_days) * 86400;
    g_autofree char* cutoff_stamp = policy == XML_RETAIN_DAYS && retention_days > 0
        ? gnc_print_time64(cutoff, "%Y%m%d%H%M%S") : nullptr;
    const char* dent;
    while ((dent = g_dir_read_name (dir)) != NULL)
    {
        gchar* name;

        /* Ensure we only evaluate GnuCash related files. */
        if (! (g_str_has_suffix (dent, ".LNK") ||
               g_str_has_suffix (dent, ".xac") /* old data file extension */ ||
               g_str_has_suffix (dent, GNC_DATAFILE_EXT) ||
               g_str_has_suffix (dent, GNC_LOGFILE_EXT)))
            continue;

        name = g_build_filename (m_dirname.c_str(), dent, (gchar*)NULL);

        /* Only evaluate files associated with the current data file. */
        if (!g_str_has_prefix (name, m_fullpath.c_str()))
        {
            g_free (name);
            continue;
        }

        /* Never remove the current data file itself */
        if (g_strcmp0 (name, m_fullpath.c_str()) == 0)
        {
            g_free (name);
            continue;
        }

        /* Test if the current file is a lock file */
        if (g_str_has_suffix (name, ".LNK"))
        {
            /* Is a lock file. Skip the active lock file */
            if ((g_strcmp0 (name, m_linkfile.c_str()) != 0) &&
                /* Only delete lock files older than the active one */
                (g_stat (name, &statbuf) == 0) &&
                (statbuf.st_mtime < lockstatbuf.st_mtime))
            {
                PINFO ("remove stale lock file: %s", name);
                g_unlink (name);
            }

            g_free (name);
            continue;
        }

        /* At this point we're sure the file's name is in one of these forms:
         * <fullpath/to/datafile><anything>.gnucash
         * <fullpath/to/datafile><anything>.xac
         * <fullpath/to/datafile><anything>.log
         *
         * To be a file generated by GnuCash, the <anything> part should consist
         * of a dot and a 14-digit timestamp. XML backups can also have a
         * sequence number for multiple saves in that second.
         */
        {
            /* Find the start of the date stamp. This takes some pointer
             * juggling, but considering the above tests, this should always
             * be safe */
            regex_t pattern;
            gchar* stamp_start = name + m_fullpath.size();
            gchar* expression = g_strdup_printf ("^\\.[[:digit:]]{14}((-[1-9][0-9]*)?\\%s|\\%s|\\.xac)$",
                                                 GNC_DATAFILE_EXT, GNC_LOGFILE_EXT);
            gboolean got_date_stamp = FALSE;

            if (regcomp (&pattern, expression, REG_EXTENDED | REG_ICASE) != 0)
                PWARN ("Cannot compile regex for date stamp");
            else if (regexec (&pattern, stamp_start, 0, NULL, 0) == 0)
                got_date_stamp = TRUE;

            regfree (&pattern);
            g_free (expression);

            if (!got_date_stamp) /* Not a gnucash created file after all... */
            {
                g_free (name);
                continue;
            }
        }

        /* The file is a backup or log file. Check the user's retention preference
         * to determine if we should keep it or not
         */
        if (policy == XML_RETAIN_NONE)
        {
            PINFO ("remove stale file: %s  - reason: preference XML_RETAIN_NONE", name);
            g_unlink (name);
        }
        else if (policy == XML_RETAIN_DAYS && retention_days > 0 &&
                 g_stat(name, &statbuf) == 0 && statbuf.st_mtime <= cutoff)
        {
            // A hard-linked backup inherits the book's mtime. Its name dates the backup.
            const char* stamp = name + m_fullpath.size() + 1;
            if (g_str_has_suffix(name, GNC_LOGFILE_EXT) ||
                (cutoff_stamp && strncmp(stamp, cutoff_stamp, 14) <= 0))
            {
                PINFO ("remove stale file: %s  - reason: retention period expired", name);
                g_unlink (name);
            }
        }
        g_free (name);
    }
    g_dir_close (dir);
}
