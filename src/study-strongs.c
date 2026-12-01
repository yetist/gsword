/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * study-strongs.c: Strong's index for the study panel
 *
 * This file is part of gsword.
 */

#include "study-panel-private.h"
#include "gsword-strong.h"
#include "window-private.h"

#include <glib/gi18n.h>

void
on_strongs_selected(GtkListBox *list, GtkListBoxRow *row, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    const gchar *key;

    (void)list;
    if (row == NULL)
        return;
    key = g_object_get_data(G_OBJECT(row), "strongs-key");
    if (key == NULL)
        return;
    gsword_study_panel_show_strong(panel, key);
}

void
gsword_study_panel_update_strongs(GswordStudyPanel *panel, GswModule *module)
{
    GError *error = NULL;
    GPtrArray *keys;
    GHashTable *seen;

    if (panel == NULL || module == NULL)
        return;
    gsword_window_clear_list(panel->strongs_list);
    keys = gsw_module_get_entry_attribute_keys(module, "Word", "Lemma",
                                               &error);
    seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    if (keys != NULL) {
        for (guint i = 0; i < keys->len; i++) {
            const gchar *key = g_ptr_array_index(keys, i);
            gchar *value = gsw_module_get_entry_attribute(
                module, "Word", "Lemma", key, &error);
            gchar **tokens;

            if (value == NULL)
                continue;
            tokens = g_strsplit_set(value, " \t\r\n", -1);
            for (guint j = 0; tokens[j] != NULL; j++) {
                gchar *token = g_strstrip(tokens[j]);
                GswordStrongTag tag;
                const gchar *display;
                GtkWidget *row;
                GtkWidget *label;

                if (*token == '\0')
                    continue;
                if (gsword_strong_tag_parse(token, &tag))
                    display = tag.canonical;
                else
                    display = token;
                if (g_hash_table_contains(seen, display)) {
                    gsword_strong_tag_clear(&tag);
                    continue;
                }
                g_hash_table_add(seen, g_strdup(display));
                row = gtk_list_box_row_new();
                label = gtk_label_new(display);
                gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
                gtk_widget_set_margin_top(label, 2);
                gtk_widget_set_margin_bottom(label, 2);
                gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
                g_object_set_data_full(G_OBJECT(row), "strongs-key",
                                       g_strdup(token), g_free);
                gtk_list_box_append(panel->strongs_list, row);
                gsword_strong_tag_clear(&tag);
            }
            g_strfreev(tokens);
            g_free(value);
        }
        g_ptr_array_unref(keys);
    }
    g_hash_table_unref(seen);
    g_clear_error(&error);
}
