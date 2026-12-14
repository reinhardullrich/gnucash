/*
 * time64.i -- SWIG interface file for type translation of time64 types
 *
 * Copyright (C) 2008 ParIT Worker Co-operative <paritinfo@parit.ca>
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of
 * the License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, contact:
 *
 * Free Software Foundation           Voice:  +1-617-542-5942
 * 51 Franklin Street, Fifth Floor    Fax:    +1-617-542-2652
 * Boston, MA  02110-1301,  USA       gnu@gnu.org
 *
 * @author Mark Jenkins, ParIT Worker Co-operative <mark@parit.ca>
 */

/** @file
    @brief SWIG interface file for type translation of time64 types
    @author Mark Jenkins, ParIT Worker Co-operative <mark@parit.ca>
    @author Jeff Green,   ParIT Worker Co-operative <jeff@parit.ca>
    @author Christoph Holtermann, mail@c-holtermann.net - modifications 2019-04
    @ingroup python_bindings */

%{
#include <math.h>

static int
python_to_time64 (PyObject *obj, time64 *seconds)
{
    PyDateTime_IMPORT;
    if (!PyDateTimeAPI)
        return 0;

    if (PyLong_Check (obj))
    {
        *seconds = PyLong_AsLongLong (obj);
        return !PyErr_Occurred ();
    }
    if (!PyDate_Check (obj))
    {
        PyErr_SetString (PyExc_ValueError, "date, datetime or integer expected");
        return 0;
    }

    struct tm local = {0};
    if (PyDateTime_Check (obj))
    {
        PyObject *offset = PyObject_CallMethod (obj, "utcoffset", NULL);
        if (!offset)
            return 0;
        int aware = offset != Py_None;
        Py_DECREF (offset);
        if (aware)
        {
            // Let Python resolve the UTC offset and ambiguous local times.
            PyObject *stamp = PyObject_CallMethod (obj, "timestamp", NULL);
            if (!stamp)
                return 0;
            double value = PyFloat_AsDouble (stamp);
            Py_DECREF (stamp);
            if (PyErr_Occurred ())
                return 0;
            if (!(value >= INT64_MIN && value < (double)INT64_MAX))
            {
                PyErr_SetString (PyExc_OverflowError, "timestamp out of range");
                return 0;
            }
            *seconds = (time64)floor (value);
            return 1;
        }
        local.tm_sec = PyDateTime_DATE_GET_SECOND (obj);
        local.tm_min = PyDateTime_DATE_GET_MINUTE (obj);
        local.tm_hour = PyDateTime_DATE_GET_HOUR (obj);
    }
    local.tm_mday = PyDateTime_GET_DAY (obj);
    local.tm_mon = PyDateTime_GET_MONTH (obj) - 1;
    local.tm_year = PyDateTime_GET_YEAR (obj) - 1900;
    *seconds = gnc_mktime (&local);
    return 1;
}
%}

%typemap(in) time64 {
    if (!python_to_time64 ($input, &$1))
        SWIG_fail;
}

// The callee must copy the value before the wrapper returns.
%typemap(in) time64 * (time64 secs) {
    if (!python_to_time64 ($input, &secs))
        SWIG_fail;
    $1 = &secs;
}

/* A typemap for converting time64 values returned from functions to
   python dates. Note that we can't use Python DateTime's fromtimestamp function because it relies upon libc's
   localtime. Note also that while we create times with timegm we retrieve it with localtime */
%typemap(out) time64 {
    if ($1 == INT64_MAX) {
        $result = Py_None;
    } else {
        PyDateTime_IMPORT;
        struct tm t;
        gnc_localtime_r(&$1, &t);
        $result = PyDateTime_FromDateAndTime(t.tm_year + 1900, t.tm_mon + 1,
                                             t.tm_mday, t.tm_hour, t.tm_min,
                                             t.tm_sec, 0);
    }
}

// functions using a pointer to time64 to return data
// these are named typemaps focussing for
//
// gboolean qof_query_date_predicate_get_date (const QofQueryPredData *pd, time64 *date)
// gboolean xaccAccountGetReconcileLastDate (const Account *acc, time64 *last_date)
// gboolean xaccAccountGetReconcilePostponeDate (const Account *acc, time64 *postpone_date)
//
// python functions return a list where the first item is the boolean return value and
// the second item is a datetime object. This could be reduced to only returning a date or
// null
//
// the modifiable argument is omitted in python function call

%typemap(in, numinputs=0) time64 *date (time64 secs) {
    $1 = &secs;
}

#ifdef HAVE_SWIG_APPENDOUTPUT
#define SWIG_APPENDOUTPUT(res, func) SWIG_AppendOutput(res, func)
#else
#define SWIG_APPENDOUTPUT(res, func) SWIG_Python_AppendOutput(res, func)
#endif

%typemap(argout) time64 *date (time64 secs) {
  PyDateTime_IMPORT;
  PyObject *tp;
  struct tm t;

  // SWIG 4.02 (maybe others?) generates a redundant variable "time64 secs20"
  // This line avoids the unused-variable warning
  (void) secs;

  // directly access return value (result) of function
  // only return datetime if TRUE
  if(result) {
      gnc_localtime_r($1, &t);
      tp = PyDateTime_FromDateAndTime(t.tm_year + 1900, t.tm_mon + 1,
                                                 t.tm_mday, t.tm_hour, t.tm_min,
                                                 t.tm_sec, 0);
      $result = SWIG_APPENDOUTPUT($result, tp);
  } else $result = SWIG_APPENDOUTPUT($result, Py_None);
}

%apply time64 *date { time64 *last_date };
%apply time64 *date { time64 *postpone_date };
