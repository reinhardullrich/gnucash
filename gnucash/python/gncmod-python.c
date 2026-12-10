/*********************************************************************
 * gncmod-python.c
 * Python in GnuCash?! Sweet.
 *
 * Copyright (c) 2011 Andy Clayton
 *********************************************************************/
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
 *                                                                  *
\********************************************************************/


#include <Python.h>
#include <config.h>
#include <errno.h>
#include <gmodule.h>
#include <glib/gstdio.h>
#include <stdio.h>

#include "gnc-filepath-utils.h"
#include "gnc-hooks.h"
#include "gnc-module.h"
#include "gnc-module-api.h"
#include "gnc-path.h"

GNC_MODULE_API_DECL(libgncmod_python)

/* version of the gnc module system interface we require */
int libgncmod_python_gnc_module_system_interface = 0;

/* module versioning uses libtool semantics. */
int libgncmod_python_gnc_module_current  = 0;
int libgncmod_python_gnc_module_revision = 0;
int libgncmod_python_gnc_module_age      = 0;


char *
libgncmod_python_gnc_module_path(void)
{
    return g_strdup("gnucash/python");
}

char *
libgncmod_python_gnc_module_description(void)
{
    return g_strdup("An embedded Python interpreter");
}

#if PY_VERSION_HEX >= 0x030b0000
// PySys_SetArgv is deprecated in 3.11
#pragma GCC diagnostic warning "-Wdeprecated-declarations"
#endif

static void
run_user_config(G_GNUC_UNUSED gpointer hook_data, G_GNUC_UNUSED gpointer user_data)
{
    gchar *filename = gnc_build_userconfig_path("config-user.py");
    GStatBuf statbuf;
    if (g_stat(filename, &statbuf) != 0)
    {
        if (errno != ENOENT)
            g_warning("Cannot access %s: %s", filename, g_strerror(errno));
    }
    else if (!S_ISREG(statbuf.st_mode))
        g_warning("Cannot run %s: expected a regular file", filename);
    else
    {
        PyObject *runpy = PyImport_ImportModule("runpy");
        PyObject *result = runpy ? PyObject_CallMethod(runpy, "run_path", "sOs",
                                                       filename, Py_None, "__main__") : NULL;
        if (!result)
        {
            /* PyErr_Print would exit the application for SystemExit. */
            PyObject *type, *value, *traceback;
            PyErr_Fetch(&type, &value, &traceback);
            PyErr_NormalizeException(&type, &value, &traceback);
            PyObject *message = value ? PyObject_Str(value) : NULL;
            const char *detail = message ? PyUnicode_AsUTF8(message) : NULL;
            g_warning("Error running %s: %s: %s", filename,
                      ((PyTypeObject*)type)->tp_name, detail ? detail : "");
            PyErr_Clear();
            PyErr_Display(type, value, traceback);
            Py_XDECREF(message);
            Py_XDECREF(traceback);
            Py_XDECREF(value);
            Py_DECREF(type);
        }
        Py_XDECREF(result);
        Py_XDECREF(runpy);
    }
    g_free(filename);
}

int
libgncmod_python_gnc_module_init(int refcount)
{
    if (refcount > 0)
        return TRUE;
#ifdef __WIN32
    wchar_t* argv = NULL;
#else
    char* argv = NULL;
#endif
    PyStatus status;
    PyConfig config;
    PyConfig_InitPythonConfig(&config);
    status = PyConfig_SetBytesArgv(&config, 0, (char * const *)&argv);
    if (PyStatus_Exception(status))
    {
        PyConfig_Clear(&config);
        return FALSE;
    }
    Py_Initialize();
    gchar *pkgdatadir = gnc_path_get_pkgdatadir();
    gchar *init_filename = g_build_filename(pkgdatadir, "python/init.py", (char*)NULL);
    g_debug("Looking for python init script at %s", init_filename);
#ifdef __WIN32
    FILE *fp = fopen(init_filename, "rb");
#else
    FILE *fp = fopen(init_filename, "r");
#endif
    if (fp)
    {
        PyRun_SimpleFile(fp, init_filename);
        fclose(fp);

        /* PyRun_InteractiveLoop(stdin, "foo"); */
    }
    else
    {
        g_warning("Unable to initialize Python module (unable to open %s)", init_filename);
    }
    g_free(init_filename);
    g_free(pkgdatadir);
    PyConfig_Clear(&config);

    gnc_hook_add_dangler(HOOK_UI_POST_STARTUP, run_user_config, NULL, NULL);
    return TRUE;
}

int
libgncmod_python_gnc_module_end(int refcount)
{
    if (refcount > 0)
        return TRUE;
    gnc_hook_remove_dangler(HOOK_UI_POST_STARTUP, run_user_config);
    Py_Finalize();
    return TRUE;
}
