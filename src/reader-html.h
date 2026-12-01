/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-html.h: build chapter HTML for the scripture reader
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_READER_HTML_H__
#define __GSWORD_READER_HTML_H__ 1

#include <gsword/gsword.h>
#include <glib.h>

G_BEGIN_DECLS

/**
 * gsword_reader_html_fragment:
 * @module: a verse-keyed #GswModule
 * @title: (out) (optional) (transfer full): chapter title
 * @language: (out) (optional) (transfer full): module language
 *
 * Builds a sanitized HTML fragment for the current chapter. Each verse is a
 * block with a stable `vN` anchor and a `gsword://verse/...` number link.
 *
 * Returns: (transfer full): a newly allocated HTML fragment, or %NULL
 */
gchar *gsword_reader_html_fragment(GswModule *module,
                                   gchar **title,
                                   gchar **language);

/**
 * gsword_reader_html_document_with_options:
 * @module: a verse-keyed #GswModule
 * @commentary: (nullable): commentary module used for availability markers
 * @show_strongs: whether to render Strong's number links
 * @show_headings: whether to render module section headings
 *
 * Builds the complete reader document with explicit Strong's link and heading
 * policies.
 *
 * Returns: (transfer full): a newly allocated HTML document, or %NULL
 */
gchar *gsword_reader_html_document_with_options(GswModule *module,
                                                GswModule *commentary,
                                                gboolean show_strongs,
                                                gboolean show_headings);

/**
 * gsword_reader_html_document:
 * @module: a verse-keyed #GswModule
 *
 * Builds a complete HTML document for the current chapter, suitable for
 * #WebKitWebView. The module key is restored after rendering.
 *
 * Returns: (transfer full): a newly allocated HTML document, or %NULL
 */
gchar *gsword_reader_html_document(GswModule *module);

G_END_DECLS

#endif /* __GSWORD_READER_HTML_H__ */
