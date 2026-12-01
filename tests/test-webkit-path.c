/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-webkit-path.c: module resource path security tests
 */

#include "gsword-webkit-path.h"

#include <glib.h>
#include <glib/gstdio.h>
#include <string.h>

static void
remove_tree(const gchar *path)
{
    GDir *dir = g_dir_open(path, 0, NULL);
    const gchar *name;

    if (dir == NULL) {
        g_remove(path);
        return;
    }

    while ((name = g_dir_read_name(dir)) != NULL) {
        gchar *child = g_build_filename(path, name, NULL);

        remove_tree(child);
        g_free(child);
    }
    g_dir_close(dir);
    g_rmdir(path);
}

static void
test_module_root(void)
{
    gchar *directory = g_dir_make_tmp("gsword-path-XXXXXX", NULL);
    gchar *file = g_build_filename(directory, "module.dat", NULL);
    gchar *root;

    g_assert_true(g_file_set_contents(file, "data", -1, NULL));

    root = gsword_webkit_module_root_from_data_path(file);
    g_assert_cmpstr(root, ==, directory);

    g_free(root);
    g_free(file);
    g_free(directory);
}

static void
test_path_resolution(void)
{
    gchar *directory = g_dir_make_tmp("gsword-path-XXXXXX", NULL);
    gchar *outside_dir = g_dir_make_tmp("gsword-outside-XXXXXX", NULL);
    gchar *images = g_build_filename(directory, "images", NULL);
    gchar *map = g_build_filename(images, "map.jpg", NULL);
    gchar *outside = g_build_filename(directory, "outside.txt", NULL);
    gchar *outside_file = g_build_filename(outside_dir, "outside.txt", NULL);
    gchar *escape = g_build_filename(directory, "escape.txt", NULL);
    gchar *inside = g_build_filename(directory, "inside.txt", NULL);
    gchar *resolved;

    g_assert_cmpint(g_mkdir_with_parents(images, 0755), ==, 0);
    g_assert_true(g_file_set_contents(map, "image", -1, NULL));
    g_assert_true(g_file_set_contents(outside, "outside", -1, NULL));
    g_assert_true(g_file_set_contents(outside_file, "outside", -1, NULL));

    g_assert_cmpint(symlink(outside_file, escape), ==, 0);
    g_assert_cmpint(symlink("images/map.jpg", inside), ==, 0);

    resolved = gsword_webkit_resolve_module_path(directory, "images/map.jpg");
    g_assert_nonnull(resolved);
    g_free(resolved);

    resolved = gsword_webkit_resolve_module_path(directory,
                                                 "images/../outside.txt");
    g_assert_null(resolved);

    resolved = gsword_webkit_resolve_module_path(directory, "../outside.txt");
    g_assert_null(resolved);

    resolved = gsword_webkit_resolve_module_path(directory, "/etc/passwd");
    g_assert_null(resolved);

    resolved = gsword_webkit_resolve_module_path(directory, "escape.txt");
    g_assert_null(resolved);

    resolved = gsword_webkit_resolve_module_path(directory, "inside.txt");
    g_assert_nonnull(resolved);
    g_free(resolved);

    resolved = gsword_webkit_resolve_module_path(directory, "images");
    g_assert_null(resolved);

    remove_tree(outside_dir);
    remove_tree(directory);
    g_free(inside);
    g_free(escape);
    g_free(outside_file);
    g_free(outside);
    g_free(map);
    g_free(images);
    g_free(outside_dir);
    g_free(directory);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/webkit-path/module-root", test_module_root);
    g_test_add_func("/webkit-path/resolution", test_path_resolution);

    return g_test_run();
}
