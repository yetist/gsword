/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * markdown.h: Markdown to safe HTML conversion
 *
 * This file is part of gsword.
 */

#ifndef GSWORD_MARKDOWN_H
#define GSWORD_MARKDOWN_H 1

#include <glib.h>

G_BEGIN_DECLS

gchar *gsword_markdown_to_html(const gchar *markdown);

G_END_DECLS

#endif /* GSWORD_MARKDOWN_H */
