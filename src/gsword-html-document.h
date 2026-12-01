/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-document.h: build safe HTML documents for module content
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_HTML_DOCUMENT_H__
#define __GSWORD_HTML_DOCUMENT_H__ 1

#include <glib.h>

G_BEGIN_DECLS

/**
 * gsword_html_document_build:
 * @title: document title, or %NULL
 * @language: BCP 47 language tag, or %NULL for English
 * @body_html: untrusted SWORD HTML fragment
 * @base_uri: base URI for the document, or %NULL
 * @module_name: module name used to rewrite module-absolute URLs, or %NULL
 * @css: stylesheet text, or %NULL for the default stylesheet
 *
 * Sanitizes @body_html, rewrites module-absolute resource paths such as
 * <literal>/images/map.jpg</literal>, and returns a complete HTML document
 * suitable for #WebKitWebView.
 *
 * Returns: (transfer full): a newly allocated HTML document
 */
gchar *gsword_html_document_build(const gchar *title,
                                  const gchar *language,
                                  const gchar *body_html,
                                  const gchar *base_uri,
                                  const gchar *module_name,
                                  const gchar *css);

/**
 * gsword_html_document_build_module:
 * @module_name: module name
 * @title: document title, or %NULL
 * @body_html: untrusted SWORD HTML fragment
 *
 * Convenience wrapper for module content. The base URI becomes
 * <literal>gsword://module/&lt;module-name&gt;/</literal>.
 *
 * Returns: (transfer full): a newly allocated HTML document
 */
gchar *gsword_html_document_build_module(const gchar *module_name,
                                         const gchar *title,
                                         const gchar *body_html);

/**
 * gsword_html_document_default_css:
 *
 * Gets the default stylesheet used for module content.
 *
 * Returns: (transfer none): static CSS text
 */
const gchar *gsword_html_document_default_css(void);

/**
 * gsword_html_document_module_uri:
 * @module_name: module name
 *
 * Builds the canonical module base URI, including a trailing slash.
 *
 * Returns: (transfer full): a newly allocated URI
 */
gchar *gsword_html_document_module_uri(const gchar *module_name);

G_END_DECLS

#endif /* __GSWORD_HTML_DOCUMENT_H__ */
