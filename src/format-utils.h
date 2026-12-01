/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * format-utils.h: shared display formatting helpers
 *
 * This file is part of gsword.
 */

#ifndef GSWORD_FORMAT_UTILS_H
#define GSWORD_FORMAT_UTILS_H 1

#include <glib.h>

G_BEGIN_DECLS

gchar *gsword_format_date(gint64 timestamp);

G_END_DECLS

#endif /* GSWORD_FORMAT_UTILS_H */
