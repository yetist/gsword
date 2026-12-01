/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-parser.h: shared HTML token parsing helpers
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_HTML_PARSER_H__
#define __GSWORD_HTML_PARSER_H__ 1

#include <glib.h>

G_BEGIN_DECLS

typedef struct {
    gchar *name;
    gboolean closing;
    gboolean self_closing;
    gchar *attrs;
} GswordHtmlTag;

gboolean gsword_html_is_name_char(gchar c);
const gchar *gsword_html_find_tag_end(const gchar *p);
gboolean gsword_html_parse_tag(const gchar *start, const gchar *end,
                               GswordHtmlTag *tag);
void gsword_html_tag_clear(GswordHtmlTag *tag);
gchar *gsword_html_find_attr(const gchar *attrs, const gchar *wanted);
const gchar *gsword_html_skip_element_content(const gchar *p,
                                              const gchar *name);
gboolean gsword_html_decode_entity_at(const gchar *p, gchar **replacement,
                                      gsize *consumed);
gboolean gsword_html_stack_contains(GPtrArray *stack, const gchar *name);

G_END_DECLS

#endif /* __GSWORD_HTML_PARSER_H__ */
