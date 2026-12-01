/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * study-lexicon.c: lexicon lookup, history and word cards
 *
 * This file is part of gsword.
 */

#include "study-panel-private.h"
#include "gsword-html-sanitizer.h"
#include "window-private.h"

#include <glib/gi18n.h>
#include <string.h>

static void save_lexicon_history(GswordStudyPanel *panel);

static void
sync_lexicon_selector(GswordStudyPanel *panel)
{
    guint count;

    if (panel->lexicon_names == NULL || panel->lexicon_name == NULL)
        return;
    count = g_list_model_get_n_items(G_LIST_MODEL(panel->lexicon_names));
    for (guint i = 0; i < count; i++) {
        const gchar *name = gtk_string_list_get_string(panel->lexicon_names, i);

        if (g_strcmp0(name, panel->lexicon_name) == 0) {
            if (gtk_drop_down_get_selected(panel->lexicon_selector) != i)
                gtk_drop_down_set_selected(panel->lexicon_selector, i);
            return;
        }
    }
}

static void
save_lexicon_preference(GswordStudyPanel *panel, const gchar *name)
{
    GSettings *settings = gsword_window_get_settings(panel->window);
    GswordStrongLanguage language;
    GswManager *manager;
    GPtrArray *infos;

    if (settings == NULL || name == NULL)
        return;
    g_settings_set_string(settings, "study-lexicon", name);
    manager = gsword_window_get_manager(panel->window);
    if (manager == NULL)
        return;
    infos = gsw_manager_get_module_infos(manager);
    for (guint i = 0; i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);

        if (g_strcmp0(gsw_module_info_get_name(info), name) != 0)
            continue;
        language = gsword_study_panel_module_info_strong_language(info);
        if (language & GSWORD_STRONG_LANGUAGE_GREEK)
            g_settings_set_string(settings, "study-lexicon-greek", name);
        if (language & GSWORD_STRONG_LANGUAGE_HEBREW)
            g_settings_set_string(settings, "study-lexicon-hebrew", name);
        break;
    }
    g_ptr_array_unref(infos);
}

void
apply_lexicon_module(GswordStudyPanel *panel, const gchar *name,
                     gboolean save_settings, gboolean sync_selector)
{
    GswManager *manager;

    if (panel == NULL)
        return;
    if (g_strcmp0(panel->lexicon_name, name) == 0 &&
        panel->lexicon_module != NULL) {
        if (save_settings)
            save_lexicon_preference(panel, name);
        if (sync_selector)
            sync_lexicon_selector(panel);
        return;
    }
    manager = gsword_window_get_manager(panel->window);
    g_free(panel->lexicon_name);
    panel->lexicon_name = g_strdup(name);
    panel->lexicon_key_style = GSWORD_STRONG_KEY_STYLE_UNKNOWN;
    g_clear_object(&panel->lexicon_module);
    if (manager != NULL && name != NULL) {
        panel->lexicon_module = gsw_manager_create_module(manager, name);
        gsword_study_panel_configure_module(panel->lexicon_module);
        gsword_study_panel_register_resources(panel);
    }
    if (save_settings)
        save_lexicon_preference(panel, name);
    if (sync_selector)
        sync_lexicon_selector(panel);
}

static GswordStrongKeyStyle
detect_lexicon_key_style(GswordStudyPanel *panel)
{
    if (panel->lexicon_key_style != GSWORD_STRONG_KEY_STYLE_UNKNOWN)
        return panel->lexicon_key_style;
    panel->lexicon_key_style = gsword_study_panel_detect_module_key_style(panel->lexicon_module);
    return panel->lexicon_key_style;
}

static void
update_lexicon_history_buttons(GswordStudyPanel *panel)
{
    guint length = panel->lexicon_history != NULL
                 ? panel->lexicon_history->len : 0;

    if (panel->lexicon_back != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_back),
                                 panel->lexicon_history_index > 0);
    if (panel->lexicon_forward != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_forward),
                                 panel->lexicon_history_index >= 0 &&
                                 (guint)(panel->lexicon_history_index + 1) <
                                 length);
}

static gboolean
strip_quote_prefix(gchar **text)
{
    static const gchar *const quotes[] = {
        "\"", "'", "\xe2\x80\x98", "\xe2\x80\x99",
        "\xe2\x80\x9c", "\xe2\x80\x9d", NULL
    };
    gchar *value = *text;

    g_strstrip(value);
    for (guint i = 0; quotes[i] != NULL; i++) {
        gsize length = strlen(quotes[i]);

        if (g_str_has_prefix(value, quotes[i])) {
            *text = g_strdup(value + length);
            g_free(value);
            g_strstrip(*text);
            return TRUE;
        }
    }
    return FALSE;
}

static gboolean
strip_quote_suffix(gchar **text)
{
    static const gchar *const quotes[] = {
        "\"", "'", "\xe2\x80\x98", "\xe2\x80\x99",
        "\xe2\x80\x9c", "\xe2\x80\x9d", NULL
    };
    gchar *value = *text;
    gsize length = strlen(value);

    g_strstrip(value);
    length = strlen(value);
    for (guint i = 0; quotes[i] != NULL; i++) {
        gsize quote_length = strlen(quotes[i]);

        if (length >= quote_length &&
            g_str_has_suffix(value, quotes[i])) {
            gchar *trimmed = g_strndup(value, length - quote_length);

            g_free(value);
            g_strstrip(trimmed);
            *text = trimmed;
            return TRUE;
        }
    }
    return FALSE;
}

static gchar *
strip_original_quotes(const gchar *word)
{
    gchar *result = g_strdup(word != NULL ? word : "");

    g_strstrip(result);
    while (strip_quote_prefix(&result) || strip_quote_suffix(&result))
        ;
    return result;
}

static gboolean
token_has_biblical_script(const gchar *token)
{
    const gchar *p = token;

    while (p != NULL && *p != '\0') {
        gunichar c = g_utf8_get_char(p);

        if ((c >= 0x0370 && c <= 0x03ff) ||
            (c >= 0x1f00 && c <= 0x1fff) ||
            (c >= 0x0590 && c <= 0x05ff) ||
            (c >= 0xfb1d && c <= 0xfb4f))
            return TRUE;
        p = g_utf8_next_char(p);
    }
    return FALSE;
}

static gchar *
extract_definition_line(const gchar *text)
{
    gchar **lines;
    gchar *fallback = NULL;
    gboolean seen_headword = FALSE;
    gchar *result = NULL;

    if (text == NULL)
        return NULL;
    lines = g_strsplit(text, "\n", -1);
    for (guint i = 0; lines[i] != NULL; i++) {
        gchar *line = g_strstrip(lines[i]);
        const gchar *p = line;
        gboolean numbered = FALSE;

        if (*line == '\0')
            continue;
        if (!seen_headword) {
            seen_headword = TRUE;
            continue;
        }
        if (fallback == NULL)
            fallback = g_strdup(line);
        while (g_ascii_isspace(*p))
            p++;
        if (g_ascii_isdigit(*p)) {
            while (g_ascii_isdigit(*p))
                p++;
            if (*p == ')' || *p == '.')
                numbered = TRUE;
        }
        if (numbered) {
            result = g_strdup(line);
            break;
        }
    }
    if (result == NULL)
        result = fallback;
    else
        g_free(fallback);
    if (result != NULL && g_utf8_strlen(result, -1) > 160) {
        gchar *shortened = g_utf8_substring(result, 0, 160);

        g_free(result);
        result = shortened;
    }
    g_strfreev(lines);
    return result;
}

static void
update_lexicon_word_card(GswordStudyPanel *panel)
{
    gchar *text;
    gchar *line = NULL;
    gchar *first_line = NULL;
    gchar **lines;
    gchar **tokens;
    gchar *original = NULL;
    gchar *rest = NULL;
    gchar *escaped_original;
    gchar *escaped_rest;
    gchar *markup;

    if (panel->lexicon_word == NULL)
        return;
    text = gsword_content_view_dup_text(panel->lexicon_view);
    if (text == NULL || *text == '\0') {
        gtk_label_set_text(panel->lexicon_word, "");
        if (panel->lexicon_definition != NULL)
            gtk_label_set_text(panel->lexicon_definition, "");
        g_free(text);
        return;
    }
    lines = g_strsplit(text, "\n", -1);
    for (guint i = 0; lines[i] != NULL && i < 12; i++) {
        gchar *candidate = g_strstrip(lines[i]);
        gchar **line_tokens;

        if (*candidate == '\0')
            continue;
        if (first_line == NULL)
            first_line = g_strdup(candidate);
        line_tokens = g_strsplit_set(candidate, " \t", -1);
        for (guint j = 0; line_tokens[j] != NULL; j++) {
            if (token_has_biblical_script(line_tokens[j])) {
                line = g_strdup(candidate);
                break;
            }
        }
        g_strfreev(line_tokens);
        if (line != NULL)
            break;
    }
    g_strfreev(lines);
    if (line == NULL && first_line != NULL)
        line = g_strdup(first_line);
    g_clear_pointer(&first_line, g_free);
    if (line == NULL || *line == '\0') {
        gtk_label_set_text(panel->lexicon_word, "");
        g_free(line);
        g_free(text);
        return;
    }
    tokens = g_strsplit_set(line, " \t", -1);
    for (guint i = 0; tokens[i] != NULL; i++) {
        if (token_has_biblical_script(tokens[i])) {
            const gchar *pos = strstr(line, tokens[i]);

            original = strip_original_quotes(tokens[i]);
            rest = pos != NULL ? g_strdup(pos + strlen(tokens[i]))
                               : g_strdup("");
            g_strstrip(rest);
            break;
        }
    }
    g_strfreev(tokens);
    if (original == NULL) {
        gchar *escaped = g_markup_escape_text(line, -1);

        gtk_label_set_markup(panel->lexicon_word, escaped);
        g_free(escaped);
    } else {
        gchar *rest_text = g_strdup(rest != NULL ? rest : "");
        gchar *pronunciation = NULL;
        gchar *open = strchr(rest_text, '{');
        gchar close_char = '}';

        if (open == NULL) {
            open = strchr(rest_text, '[');
            close_char = ']';
        }
        gchar *close = open != NULL ? strchr(open, close_char) : NULL;

        if (open != NULL && close != NULL && close > open) {
            pronunciation = g_strndup(open + 1,
                                      (gsize)(close - open - 1));
            *open = '\0';
            g_strstrip(rest_text);
        }
        escaped_original = g_markup_escape_text(original, -1);
        escaped_rest = g_markup_escape_text(rest_text, -1);
        if (pronunciation != NULL && *pronunciation != '\0') {
            gchar *escaped_pron = g_markup_escape_text(pronunciation, -1);

            markup = g_strdup_printf(
                "<span size=\"x-large\" weight=\"bold\">%s</span>"
                "  <span size=\"small\">%s</span>"
                "  <span size=\"small\"><i>[%s]</i></span>",
                escaped_original, escaped_rest, escaped_pron);
            g_free(escaped_pron);
        } else {
            markup = g_strdup_printf(
                "<span size=\"x-large\" weight=\"bold\">%s</span>"
                "  <span size=\"small\">%s</span>",
                escaped_original, escaped_rest);
        }
        gtk_label_set_markup(panel->lexicon_word, markup);
        g_free(markup);
        g_free(pronunciation);
        g_free(rest_text);
        g_free(escaped_rest);
        g_free(escaped_original);
        g_free(rest);
        g_free(original);
    }
    if (panel->lexicon_definition != NULL) {
        gchar *definition = extract_definition_line(text);

        gtk_label_set_text(panel->lexicon_definition,
                           definition != NULL ? definition : "");
        g_free(definition);
    }
    g_free(line);
    g_free(text);
}

void
update_lexicon_context(GswordStudyPanel *panel, const gchar *key)
{
    GswordStrongTag tag;
    gchar *text;

    if (panel->lexicon_context == NULL)
        return;
    if (key == NULL || *key == '\0') {
        gtk_label_set_text(panel->lexicon_context, "");
        if (panel->lexicon_find != NULL)
            gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_find), FALSE);
        if (panel->lexicon_copy != NULL)
            gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_copy), FALSE);
        return;
    }
    if (gsword_strong_tag_parse(key, &tag)) {
        text = g_strdup_printf("%s · %s · %s", tag.canonical,
                               gsword_strong_language_name(tag.language),
                               panel->lexicon_name != NULL
                               ? panel->lexicon_name : "");
        if (panel->lexicon_find != NULL)
            gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_find), TRUE);
        if (panel->lexicon_copy != NULL)
            gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_copy), TRUE);
        gsword_strong_tag_clear(&tag);
    } else {
        text = g_strdup_printf("%s · %s",
                               panel->lexicon_name != NULL
                               ? panel->lexicon_name : "",
                               key);
        if (panel->lexicon_find != NULL)
            gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_find), FALSE);
        if (panel->lexicon_copy != NULL)
            gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_copy), TRUE);
    }
    gtk_label_set_text(panel->lexicon_context, text);
    g_free(text);
}

static void
record_lexicon_history(GswordStudyPanel *panel, const gchar *module,
                       const gchar *key)
{
    LexiconHistoryEntry *entry;

    if (panel->lexicon_history_navigating || key == NULL || *key == '\0')
        return;
    if (panel->lexicon_history == NULL)
        return;

    if (panel->lexicon_history_index >= 0 &&
        (guint)panel->lexicon_history_index < panel->lexicon_history->len) {
        LexiconHistoryEntry *current = g_ptr_array_index(
            panel->lexicon_history, panel->lexicon_history_index);

        if (g_strcmp0(current->module, module) == 0 &&
            g_strcmp0(current->key, key) == 0)
            return;
        while (panel->lexicon_history->len >
               (guint)(panel->lexicon_history_index + 1))
            g_ptr_array_remove_index(panel->lexicon_history,
                                     panel->lexicon_history->len - 1);
    }

    entry = g_new0(LexiconHistoryEntry, 1);
    entry->module = g_strdup(module);
    entry->key = g_strdup(key);
    g_ptr_array_add(panel->lexicon_history, entry);
    panel->lexicon_history_index = panel->lexicon_history->len - 1;

    if (panel->lexicon_history->len > 50) {
        g_ptr_array_remove_index(panel->lexicon_history, 0);
        panel->lexicon_history_index--;
    }
    update_lexicon_history_buttons(panel);
    rebuild_lexicon_history_list(panel);
    save_lexicon_history(panel);
}

static void
save_lexicon_history(GswordStudyPanel *panel)
{
    GSettings *settings = gsword_window_get_settings(panel->window);
    GPtrArray *items;

    if (settings == NULL || panel->lexicon_history == NULL)
        return;
    items = g_ptr_array_new_with_free_func(g_free);
    for (guint i = 0; i < panel->lexicon_history->len; i++) {
        LexiconHistoryEntry *entry = g_ptr_array_index(
            panel->lexicon_history, i);
        gchar *item = g_strdup_printf("%s\t%s",
                                      entry->module != NULL
                                      ? entry->module : "",
                                      entry->key != NULL ? entry->key : "");

        g_ptr_array_add(items, item);
    }
    g_ptr_array_add(items, NULL);
    g_settings_set_strv(settings, "study-lexicon-history",
                        (const gchar * const *)items->pdata);
    g_ptr_array_unref(items);
}

void
load_lexicon_history(GswordStudyPanel *panel, GSettings *settings)
{
    gchar **items;
    guint length;

    if (panel->lexicon_history == NULL)
        return;
    while (panel->lexicon_history->len > 0)
        g_ptr_array_remove_index(panel->lexicon_history,
                                 panel->lexicon_history->len - 1);
    panel->lexicon_history_index = -1;

    items = g_settings_get_strv(settings, "study-lexicon-history");
    length = items != NULL ? g_strv_length(items) : 0;
    for (guint i = 0; i < length; i++) {
        gchar **fields = g_strsplit(items[i], "\t", 2);

        if (fields[0] != NULL && fields[1] != NULL && *fields[1] != '\0') {
            LexiconHistoryEntry *entry = g_new0(LexiconHistoryEntry, 1);

            entry->module = g_strdup(fields[0]);
            entry->key = g_strdup(fields[1]);
            g_ptr_array_add(panel->lexicon_history, entry);
        }
        g_strfreev(fields);
    }
    g_strfreev(items);
    if (panel->lexicon_history->len > 50) {
        while (panel->lexicon_history->len > 50)
            g_ptr_array_remove_index(panel->lexicon_history, 0);
    }
    if (panel->lexicon_history->len > 0)
        panel->lexicon_history_index = panel->lexicon_history->len - 1;
    update_lexicon_history_buttons(panel);
    rebuild_lexicon_history_list(panel);
}

static void
open_lexicon_history_index(GswordStudyPanel *panel, gint target)
{
    LexiconHistoryEntry *entry;

    if (panel->lexicon_history == NULL || target < 0 ||
        (guint)target >= panel->lexicon_history->len)
        return;
    entry = g_ptr_array_index(panel->lexicon_history, target);
    panel->lexicon_history_index = target;
    panel->lexicon_history_navigating = TRUE;
    if (entry->module != NULL && *entry->module != '\0')
        apply_lexicon_module(panel, entry->module, TRUE, TRUE);
    gtk_editable_set_text(GTK_EDITABLE(panel->lexicon_entry), entry->key);
    lexicon_lookup(panel);
    panel->lexicon_history_navigating = FALSE;
    update_lexicon_history_buttons(panel);
    rebuild_lexicon_history_list(panel);
}

static void
navigate_lexicon_history(GswordStudyPanel *panel, gint delta)
{
    open_lexicon_history_index(panel,
                               panel->lexicon_history_index + delta);
}

void
rebuild_lexicon_history_list(GswordStudyPanel *panel)
{
    GtkWidget *child;

    if (panel->lexicon_history_list == NULL)
        return;
    while ((child = gtk_widget_get_first_child(
                GTK_WIDGET(panel->lexicon_history_list))) != NULL)
        gtk_list_box_remove(panel->lexicon_history_list, child);
    if (panel->lexicon_history == NULL || panel->lexicon_history->len == 0) {
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label = gtk_label_new(_("No history"));

        gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
        gtk_widget_add_css_class(label, "dim-label");
        gtk_widget_set_margin_top(label, 6);
        gtk_widget_set_margin_bottom(label, 6);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        gtk_list_box_append(panel->lexicon_history_list, row);
        return;
    }
    for (gint i = (gint)panel->lexicon_history->len - 1; i >= 0; i--) {
        LexiconHistoryEntry *entry = g_ptr_array_index(
            panel->lexicon_history, i);
        GtkWidget *row = gtk_list_box_row_new();
        GtkWidget *label = gtk_label_new(NULL);
        gchar *text = g_strdup_printf("%s · %s",
                                      entry->module != NULL
                                      ? entry->module : "",
                                      entry->key != NULL ? entry->key : "");

        gtk_label_set_text(GTK_LABEL(label), text);
        gtk_label_set_xalign(GTK_LABEL(label), 0.0f);
        gtk_label_set_ellipsize(GTK_LABEL(label), PANGO_ELLIPSIZE_END);
        gtk_widget_set_margin_top(label, 4);
        gtk_widget_set_margin_bottom(label, 4);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), label);
        g_object_set_data(G_OBJECT(row), "lexicon-history-index",
                          GINT_TO_POINTER(i));
        gtk_list_box_append(panel->lexicon_history_list, row);
        g_free(text);
    }
}

void
on_lexicon_history_activated(GtkListBox *list, GtkListBoxRow *row,
                             gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    GtkWidget *popover;

    (void)list;
    if (row == NULL)
        return;
    open_lexicon_history_index(
        panel, GPOINTER_TO_INT(g_object_get_data(
                   G_OBJECT(row), "lexicon-history-index")));
    popover = gtk_widget_get_ancestor(GTK_WIDGET(row), GTK_TYPE_POPOVER);
    if (popover != NULL)
        gtk_popover_popdown(GTK_POPOVER(popover));
}

void
on_lexicon_find(GtkButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    const gchar *key;
    GswordStrongTag tag;

    (void)button;
    key = gtk_editable_get_text(GTK_EDITABLE(panel->lexicon_entry));
    if (key == NULL || !gsword_strong_tag_parse(key, &tag))
        return;
    gsword_window_search_attribute(panel->window, "Word", "Lemma",
                                   tag.canonical);
    gsword_strong_tag_clear(&tag);
}

void
on_lexicon_original(GtkButton *button, gpointer user_data)
{
    (void)button;
    gsword_study_panel_show_original(user_data);
}

void
on_lexicon_copy(GtkButton *button, gpointer user_data)
{
    GswordStudyPanel *panel = user_data;
    GdkClipboard *clipboard;
    gchar *text;

    (void)button;
    text = gsword_content_view_dup_text(panel->lexicon_view);
    if (text == NULL || *text == '\0') {
        g_free(text);
        text = g_strdup(gtk_editable_get_text(GTK_EDITABLE(
            panel->lexicon_entry)));
    }
    if (text == NULL || *text == '\0') {
        g_free(text);
        return;
    }
    clipboard = gdk_display_get_clipboard(gdk_display_get_default());
    gdk_clipboard_set_text(clipboard, text);
    g_free(text);
    gsword_window_toast(panel->window, _("Lexicon entry copied"));
}

void
on_lexicon_back(GtkButton *button, gpointer user_data)
{
    (void)button;
    navigate_lexicon_history(user_data, -1);
}

void
on_lexicon_forward(GtkButton *button, gpointer user_data)
{
    (void)button;
    navigate_lexicon_history(user_data, 1);
}

void
lexicon_lookup(GswordStudyPanel *panel)
{
    GError *error = NULL;
    const gchar *key;
    gchar *resolved_key = NULL;
    gchar *html = NULL;
    GPtrArray *candidates = NULL;
    GswordStrongTag tag;

    gsword_study_panel_ensure_modules(panel);
    gsword_study_panel_ensure_view(panel, STUDY_VIEW_LEXICON);
    if (panel->lexicon_module == NULL) {
        gsword_content_view_set_text(panel->lexicon_view,
                                     _("No lexicon module is installed."));
        return;
    }
    key = gtk_editable_get_text(GTK_EDITABLE(panel->lexicon_entry));
    if (key == NULL || *key == '\0')
        return;
    update_lexicon_context(panel, key);

    if (gsword_strong_tag_parse(key, &tag)) {
        candidates = gsword_strong_tag_candidates(
            &tag, detect_lexicon_key_style(panel));
        gsword_strong_tag_clear(&tag);
    } else {
        candidates = g_ptr_array_new_with_free_func(g_free);
        g_ptr_array_add(candidates, g_strdup(key));
    }

    for (guint i = 0; i < candidates->len; i++) {
        const gchar *candidate = g_ptr_array_index(candidates, i);

        if (!gsw_module_set_key_text(panel->lexicon_module, candidate, &error))
            continue;
        html = gsw_module_get_render_html(panel->lexicon_module, &error);
        if (html != NULL && *html != '\0') {
            resolved_key = g_strdup(candidate);
            break;
        }
        g_clear_pointer(&html, g_free);
        g_clear_error(&error);
    }

    if (html != NULL && *html != '\0') {
        gsword_content_view_set_module_html(panel->lexicon_view,
                                            panel->lexicon_name,
                                            resolved_key != NULL
                                            ? resolved_key : key,
                                            html);
        record_lexicon_history(panel, panel->lexicon_name, key);
    } else {
        gsword_content_view_set_text(panel->lexicon_view,
                                     _("No entry for this lexicon key."));
    }
    update_lexicon_word_card(panel);

    g_free(resolved_key);
    g_free(html);
    g_clear_error(&error);
    g_ptr_array_unref(candidates);
}
