/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * format-utils.c: shared display formatting helpers
 *
 * This file is part of gsword.
 */

#include "format-utils.h"

gchar *
gsword_format_date(gint64 timestamp)
{
    GDateTime *date = g_date_time_new_from_unix_local(timestamp);
    gchar *text;

    if (date == NULL)
        return g_strdup("");
    text = g_date_time_format(date, "%Y-%m-%d");
    g_date_time_unref(date);
    return text;
}
