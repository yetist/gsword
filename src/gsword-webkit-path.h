/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-webkit-path.h: safe module resource path resolution
 *
 * This file is part of gsword.
 */

#ifndef __GSWORD_WEBKIT_PATH_H__
#define __GSWORD_WEBKIT_PATH_H__ 1

#include <glib.h>

G_BEGIN_DECLS

/**
 * gsword_webkit_module_root_from_data_path:
 * @data_path: absolute module data path from #GswModuleInfo
 *
 * Returns the directory that contains module resources. For file-backed
 * modules this is the parent directory; for directory-backed modules it is
 * the directory itself.
 *
 * Returns: (transfer full): a newly allocated root path, or %NULL
 */
gchar *gsword_webkit_module_root_from_data_path(const gchar *data_path);

/**
 * gsword_webkit_resolve_module_path:
 * @module_root: absolute module root directory
 * @relative: module-relative resource path
 *
 * Resolves @relative inside @module_root and rejects absolute paths, parent
 * segments, symlink escapes and non-regular files.
 *
 * Returns: (transfer full): a newly allocated real path, or %NULL if unsafe
 */
gchar *gsword_webkit_resolve_module_path(const gchar *module_root,
                                         const gchar *relative);

G_END_DECLS

#endif /* __GSWORD_WEBKIT_PATH_H__ */
