/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-sanitizer.h: sanitize SWORD module HTML
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_HTML_SANITIZER_H__
#define __GSWORD_HTML_SANITIZER_H__ 1

#include <glib.h>

G_BEGIN_DECLS

/**
 * gsword_html_sanitize:
 * @html: untrusted HTML fragment from a SWORD module
 *
 * Sanitizes an HTML fragment for display in a #WebKitWebView. Only a small
 * whitelist of tags and attributes is kept, remote URLs are rejected, script
 * content is removed, and the output is always balanced.
 *
 * Returns: (transfer full): a newly allocated safe HTML fragment
 */
gchar *gsword_html_sanitize(const gchar *html);

/**
 * gsword_html_to_text:
 * @html: HTML fragment
 *
 * Converts HTML to readable plain text. Used for copy, preview and other
 * plain-text output.
 *
 * Returns: (transfer full): a newly allocated plain text string
 */
gchar *gsword_html_to_text(const gchar *html);

/**
 * gsword_html_url_is_allowed:
 * @url: URL or path from module content
 * @for_image: whether the URL is used by an image
 *
 * Checks whether a URL may appear in sanitized module HTML. Relative paths,
 * fragments and gsword: URLs are allowed. Remote and script URLs are not.
 *
 * Returns: %TRUE if the URL is safe
 */
gboolean gsword_html_url_is_allowed(const gchar *url, gboolean for_image);

G_END_DECLS

#endif /* __GSWORD_HTML_SANITIZER_H__ */
