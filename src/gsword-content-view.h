/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-content-view.h: read-only rich content view
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_CONTENT_VIEW_H__
#define __GSWORD_CONTENT_VIEW_H__ 1

#include <gtk/gtk.h>
#include <gsword/gsw-manager.h>

G_BEGIN_DECLS

#define GSWORD_TYPE_CONTENT_VIEW (gsword_content_view_get_type())
G_DECLARE_FINAL_TYPE(GswordContentView, gsword_content_view,
                     GSWORD, CONTENT_VIEW, GObject)

/**
 * gsword_content_view_new:
 *
 * Creates a read-only WebKitGTK content view.
 *
 * Returns: (transfer full): a new #GswordContentView
 */
GswordContentView *gsword_content_view_new(void);

/**
 * gsword_content_view_get_widget:
 * @self: a #GswordContentView
 *
 * Gets the widget to pack into a container. The view owns the widget.
 *
 * Returns: (transfer none): the view widget
 */
GtkWidget *gsword_content_view_get_widget(GswordContentView *self);

/**
 * gsword_content_view_dup_text:
 * @self: a #GswordContentView
 *
 * Gets the plain text corresponding to the current content. For HTML content
 * this is the text extracted from the fragment.
 *
 * Returns: (transfer full): a newly allocated plain text string
 */
gchar *gsword_content_view_dup_text(GswordContentView *self);

/**
 * gsword_content_view_set_manager:
 * @self: a #GswordContentView
 * @manager: a #GswManager, or %NULL
 *
 * Registers module resource directories for gsword:// module URLs. The view
 * does not take ownership of @manager.
 */
void gsword_content_view_set_manager(GswordContentView *self,
                                     GswManager *manager);

/**
 * gsword_content_view_set_text:
 * @self: a #GswordContentView
 * @text: plain text, or %NULL
 *
 * Replaces the content with plain text rendered as a safe HTML
 * `<pre>` block.
 */
void gsword_content_view_set_text(GswordContentView *self, const gchar *text);

/**
 * gsword_content_view_set_html:
 * @self: a #GswordContentView
 * @html: a complete, already sanitized HTML document
 * @base_uri: document base URI, or %NULL
 *
 * Loads a complete HTML document. Use gsword_content_view_set_module_html()
 * for untrusted module fragments.
 */
void gsword_content_view_set_html(GswordContentView *self,
                                  const gchar *html,
                                  const gchar *base_uri);

/**
 * gsword_content_view_set_module_html:
 * @self: a #GswordContentView
 * @module_name: module name
 * @title: document title, or %NULL
 * @fragment: untrusted SWORD HTML fragment
 *
 * Sanitizes @fragment, builds a complete document, and loads it.
 */
void gsword_content_view_set_module_html(GswordContentView *self,
                                         const gchar *module_name,
                                         const gchar *title,
                                         const gchar *fragment);

/**
 * gsword_content_view_set_module_html_with_language:
 * @self: a #GswordContentView
 * @module_name: module name
 * @title: document title, or %NULL
 * @fragment: untrusted SWORD HTML fragment
 * @language: (nullable): document language for direction and typography
 *
 * Like gsword_content_view_set_module_html(), but passes @language to the
 * document builder so Hebrew/Arabic content can be marked RTL.
 */
void gsword_content_view_set_module_html_with_language(
    GswordContentView *self, const gchar *module_name, const gchar *title,
    const gchar *fragment, const gchar *language);

/**
 * gsword_content_view_add_document_script:
 * @self: a #GswordContentView
 * @script: JavaScript source
 *
 * Adds a trusted application script to HTML documents. The script can send
 * messages with `window.webkit.messageHandlers.gsword.postMessage()`; the
 * content view emits #GswordContentView::script-message with the string.
 */
void gsword_content_view_add_document_script(GswordContentView *self,
                                             const gchar *script);

/**
 * gsword_content_view_evaluate_javascript:
 * @self: a #GswordContentView
 * @script: JavaScript source
 *
 * Runs JavaScript in the document.
 */
void gsword_content_view_evaluate_javascript(GswordContentView *self,
                                             const gchar *script);

/**
 * gsword_content_view_copy_selection:
 * @self: a #GswordContentView
 *
 * Copies the current HTML selection to the clipboard.
 */
void gsword_content_view_copy_selection(GswordContentView *self);

/**
 * gsword_content_view_set_zoom:
 * @self: a #GswordContentView
 * @zoom: zoom factor, where 1.0 is normal
 *
 * Sets the content zoom factor.
 */
void gsword_content_view_set_zoom(GswordContentView *self, gdouble zoom);

/**
 * gsword_content_view_find:
 * @self: a #GswordContentView
 * @text: search text
 * @forward: search direction
 *
 * Starts a new search or moves to the next/previous match.
 */
void gsword_content_view_find(GswordContentView *self,
                              const gchar *text,
                              gboolean forward);

/**
 * gsword_content_view_find_next:
 * @self: a #GswordContentView
 *
 * Moves to the next match of the current search.
 */
void gsword_content_view_find_next(GswordContentView *self);

/**
 * gsword_content_view_find_previous:
 * @self: a #GswordContentView
 *
 * Moves to the previous match of the current search.
 */
void gsword_content_view_find_previous(GswordContentView *self);

/**
 * gsword_content_view_find_stop:
 * @self: a #GswordContentView
 *
 * Clears search highlighting and selection.
 */
void gsword_content_view_find_stop(GswordContentView *self);

G_END_DECLS

#endif /* __GSWORD_CONTENT_VIEW_H__ */
