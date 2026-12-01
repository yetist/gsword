/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-markup.h: convert simple module HTML to Pango markup
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_HTML_MARKUP_H__
#define __GSWORD_HTML_MARKUP_H__ 1

#include <glib.h>

G_BEGIN_DECLS

/**
 * gsword_html_to_pango_markup:
 * @html: module metadata text or HTML fragment
 * @needs_web_fallback: (out) (optional): set to %TRUE when the content uses
 *                      HTML features that Pango cannot represent
 *
 * Converts the simple HTML used by SWORD module metadata (About, Copyright)
 * to Pango markup suitable for #GtkLabel. The input is treated as untrusted:
 * tags are whitelisted, text and attributes are escaped, scripts and remote
 * resources are never preserved.
 *
 * Supported features include paragraphs, line breaks, headings, bold,
 * italic, underline, strike-through, sub/sup, lists, code, and http/https/
 * mailto links. Tables, images and unknown block layout set
 * @needs_web_fallback and are reduced to readable text.
 *
 * Returns: (transfer full): Pango markup, or an empty string
 */
gchar *gsword_html_to_pango_markup(const gchar *html,
                                   gboolean *needs_web_fallback);

G_END_DECLS

#endif /* __GSWORD_HTML_MARKUP_H__ */
