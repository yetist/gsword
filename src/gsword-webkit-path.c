/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-webkit-path.c: safe module resource path resolution
 */

#include "gsword-webkit-path.h"

#include <stdlib.h>
#include <string.h>

gchar *
gsword_webkit_module_root_from_data_path(const gchar *data_path)
{
    if (data_path == NULL || *data_path == '\0')
        return NULL;
    if (g_file_test(data_path, G_FILE_TEST_IS_DIR))
        return g_strdup(data_path);
    return g_path_get_dirname(data_path);
}

gchar *
gsword_webkit_resolve_module_path(const gchar *module_root,
                                  const gchar *relative)
{
    gchar **parts;
    gchar *candidate;
    gchar *root_real;
    gchar *candidate_real;
    gchar *result = NULL;

    if (module_root == NULL || relative == NULL)
        return NULL;

    while (*relative == '/')
        relative++;
    if (*relative == '\0')
        return NULL;

    parts = g_strsplit(relative, "/", -1);
    for (guint i = 0; parts[i] != NULL; i++) {
        if (g_strcmp0(parts[i], "..") == 0) {
            g_strfreev(parts);
            return NULL;
        }
    }
    g_strfreev(parts);

    candidate = g_build_filename(module_root, relative, NULL);
    root_real = realpath(module_root, NULL);
    candidate_real = realpath(candidate, NULL);
    if (root_real == NULL || candidate_real == NULL)
        goto out;

    if (!g_str_has_prefix(candidate_real, root_real))
        goto out;
    if (candidate_real[strlen(root_real)] != '\0' &&
        candidate_real[strlen(root_real)] != G_DIR_SEPARATOR)
        goto out;
    if (!g_file_test(candidate_real, G_FILE_TEST_IS_REGULAR))
        goto out;

    result = g_strdup(candidate_real);

out:
    free(root_real);
    free(candidate_real);
    g_free(candidate);
    return result;
}
