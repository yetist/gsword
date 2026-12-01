/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-webkit-context.h: shared WebKitGTK context and gsword:// scheme
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_WEBKIT_CONTEXT_H__
#define __GSWORD_WEBKIT_CONTEXT_H__ 1

#include <gsword/gsw-manager.h>
#include <glib-object.h>

G_BEGIN_DECLS

#define GSWORD_TYPE_WEBKIT_CONTEXT (gsword_webkit_context_get_type())
G_DECLARE_FINAL_TYPE(GswordWebKitContext, gsword_webkit_context,
                     GSWORD, WEBKIT_CONTEXT, GObject)

/**
 * gsword_webkit_context_get_default:
 *
 * Gets the process-wide WebKit context wrapper. The first call registers the
 * gsword:// URI scheme on the default WebKitWebContext.
 *
 * Returns: (transfer none): the shared context
 */
GswordWebKitContext *gsword_webkit_context_get_default(void);

/**
 * gsword_webkit_context_register_module:
 * @self: a #GswordWebKitContext
 * @name: SWORD module name
 * @data_path: absolute module data path
 *
 * Makes a module's resource directory available through
 * gsword://module/&lt;name&gt;/.
 */
void gsword_webkit_context_register_module(GswordWebKitContext *self,
                                           const gchar *name,
                                           const gchar *data_path);

/**
 * gsword_webkit_context_register_manager:
 * @self: a #GswordWebKitContext
 * @manager: a #GswManager
 *
 * Registers the resource directories of every installed module.
 */
void gsword_webkit_context_register_manager(GswordWebKitContext *self,
                                            GswManager *manager);

/**
 * gsword_webkit_context_has_module:
 * @self: a #GswordWebKitContext
 * @name: module name
 *
 * Returns: %TRUE if the module has a registered resource directory
 */
gboolean gsword_webkit_context_has_module(GswordWebKitContext *self,
                                          const gchar *name);

/**
 * gsword_webkit_context_set_css:
 * @self: a #GswordWebKitContext
 * @css: stylesheet text, or %NULL to restore the default
 *
 * Sets the stylesheet served as gsword://app/theme.css.
 */
void gsword_webkit_context_set_css(GswordWebKitContext *self,
                                   const gchar *css);

/**
 * gsword_webkit_context_get_css:
 * @self: a #GswordWebKitContext
 *
 * Returns: (transfer none): the current stylesheet
 */
const gchar *gsword_webkit_context_get_css(GswordWebKitContext *self);

G_END_DECLS

#endif /* __GSWORD_WEBKIT_CONTEXT_H__ */
