/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * study-original.c: original-language and interlinear study views
 *
 * This file is part of gsword.
 */

#include "study-panel-private.h"
#include "gsword-html-sanitizer.h"
#include "window-private.h"

#include <glib/gi18n.h>
#include <string.h>

static gboolean
module_info_is_original_language(GswModuleInfo *info, gchar **language)
{
    const gchar *code;
    gchar *description;
    gchar *name;
    gchar *lower;
    gboolean original = FALSE;

    if (info == NULL ||
        gsw_module_info_get_module_type(info) != GSW_MODULE_TYPE_BIBLES)
        return FALSE;
    {
        gchar **features = gsw_module_info_get_values(info, "Feature");

        if (features != NULL) {
            gboolean found = FALSE;

            for (guint i = 0; features[i] != NULL && !found; i++) {
                gchar *lower_feature = g_ascii_strdown(features[i], -1);

                if (strstr(lower_feature, "greek") != NULL) {
                    if (language != NULL)
                        *language = g_strdup("grc");
                    found = TRUE;
                } else if (strstr(lower_feature, "hebrew") != NULL) {
                    if (language != NULL)
                        *language = g_strdup("he");
                    found = TRUE;
                }
                g_free(lower_feature);
            }
            g_strfreev(features);
            if (found)
                return TRUE;
        }
    }
    code = gsw_module_info_get_language(info);
    if (code != NULL) {
        if (g_str_has_prefix(code, "grc") ||
            g_str_has_prefix(code, "el-") ||
            g_strcmp0(code, "el") == 0) {
            if (language != NULL)
                *language = g_strdup("grc");
            return TRUE;
        }
        if (g_str_has_prefix(code, "hbo") ||
            g_str_has_prefix(code, "he-") ||
            g_strcmp0(code, "he") == 0) {
            if (language != NULL)
                *language = g_strdup("he");
            return TRUE;
        }
    }
    description = g_ascii_strdown(
        gsw_module_info_get_description(info) != NULL
        ? gsw_module_info_get_description(info) : "", -1);
    name = g_ascii_strdown(gsw_module_info_get_name(info), -1);
    lower = g_strconcat(description, " ", name, NULL);
    if (strstr(lower, "septuagint") != NULL || strstr(lower, " lxx") != NULL ||
        strstr(lower, "greek") != NULL) {
        original = TRUE;
        if (language != NULL)
            *language = g_strdup("grc");
    } else if (strstr(lower, "hebrew") != NULL ||
               strstr(lower, "tanakh") != NULL) {
        original = TRUE;
        if (language != NULL)
            *language = g_strdup("he");
    }
    g_free(lower);
    g_free(name);
    g_free(description);
    return original;
}

void
gsword_study_panel_apply_original_module(GswordStudyPanel *panel, const gchar *name,
                      gboolean save_settings)
{
    GswManager *manager;
    GPtrArray *infos;

    if (panel == NULL)
        return;
    manager = gsword_window_get_manager(panel->window);
    g_free(panel->original_name);
    panel->original_name = g_strdup(name);
    g_clear_pointer(&panel->original_language, g_free);
    g_clear_object(&panel->original_module);
    if (name == NULL || *name == '\0')
        return;
    if (manager != NULL) {
        panel->original_module = gsw_manager_create_module(manager, name);
        gsword_study_panel_configure_module(panel->original_module);
    }
    infos = manager != NULL ? gsw_manager_get_module_infos(manager) : NULL;
    if (infos != NULL) {
        for (guint i = 0; i < infos->len; i++) {
            GswModuleInfo *info = g_ptr_array_index(infos, i);

            if (g_strcmp0(gsw_module_info_get_name(info), name) == 0) {
                module_info_is_original_language(info,
                                                 &panel->original_language);
                break;
            }
        }
        g_ptr_array_unref(infos);
    }
    if (save_settings) {
        GSettings *settings = gsword_window_get_settings(panel->window);

        if (settings != NULL)
            g_settings_set_string(settings, "study-original-module", name);
    }
    gsword_study_panel_register_resources(panel);
}

static gchar *
strong_gloss(GswModule *lexicon, GswordStrongKeyStyle style,
             const gchar *strong)
{
    GswordStrongTag tag;
    GPtrArray *candidates;
    gchar *result = NULL;

    if (lexicon == NULL || strong == NULL ||
        !gsword_strong_tag_parse(strong, &tag))
        return NULL;
    candidates = gsword_strong_tag_candidates(&tag, style);
    gsword_strong_tag_clear(&tag);
    for (guint i = 0; i < candidates->len; i++) {
        const gchar *candidate = g_ptr_array_index(candidates, i);
        GError *error = NULL;
        gchar *text;

        if (!gsw_module_set_key_text(lexicon, candidate, &error)) {
            g_clear_error(&error);
            continue;
        }
        text = gsw_module_get_text(lexicon, &error);
        if (text != NULL && *text != '\0') {
            gchar *newline = strchr(text, '\n');

            result = newline != NULL
                   ? g_strndup(text, (gsize)(newline - text))
                   : g_strdup(text);
            g_strstrip(result);
            g_free(text);
            g_clear_error(&error);
            break;
        }
        g_free(text);
        g_clear_error(&error);
    }
    g_ptr_array_unref(candidates);
    if (result != NULL && *result == '\0')
        g_clear_pointer(&result, g_free);
    return result;
}

static void
collect_translation_words(const gchar *html, GHashTable *map,
                          GString *untagged)
{
    GRegex *regex;
    GMatchInfo *match = NULL;

    if (html == NULL || map == NULL)
        return;
    regex = g_regex_new(
        "<span[^>]*class=\"gsw-word\"[^>]*>(.*?)</span>",
        G_REGEX_CASELESS | G_REGEX_DOTALL, 0, NULL);
    if (regex == NULL)
        return;
    if (g_regex_match(regex, html, 0, &match)) {
        do {
            gchar *inner = g_match_info_fetch(match, 1);
            gchar *anchor = strstr(inner, "<a ");
            gchar *word_html = anchor != NULL
                             ? g_strndup(inner, (gsize)(anchor - inner))
                             : g_strdup(inner);
            gchar *word = gsword_html_to_text(word_html);
            gchar *strong = NULL;

            g_strstrip(word);
            if (anchor != NULL && *word != '\0') {
                const gchar *href = strstr(
                    anchor, "href=\"gsword://strong/");

                if (href != NULL) {
                    const gchar *start = href + strlen(
                        "href=\"gsword://strong/");
                    const gchar *end = strchr(start, '"');

                    if (end != NULL)
                        strong = g_strndup(start, (gsize)(end - start));
                }
            }
            if (strong != NULL && *strong != '\0') {
                gchar *decoded = g_uri_unescape_string(strong, NULL);
                const gchar *key = decoded != NULL ? decoded : strong;
                const gchar *old = g_hash_table_lookup(map, key);

                if (old != NULL) {
                    gchar *combined = g_strdup_printf("%s %s", old, word);

                    g_hash_table_replace(map, g_strdup(key), combined);
                } else {
                    g_hash_table_insert(map, g_strdup(key), g_strdup(word));
                }
                g_free(decoded);
            } else if (untagged != NULL && *word != '\0') {
                if (untagged->len > 0)
                    g_string_append_c(untagged, ' ');
                g_string_append(untagged, word);
            }
            g_free(strong);
            g_free(word);
            g_free(word_html);
            g_free(inner);
        } while (g_match_info_next(match, NULL));
    }
    g_match_info_free(match);
    g_regex_unref(regex);
}

static GHashTable *
translation_word_map(GswordStudyPanel *panel, GString **untagged_out)
{
    GswordWindow *window = panel->window;
    GswModule *module = gsword_window_get_module(window);
    const gchar *option;
    gchar *saved_option = NULL;
    gchar *html = NULL;
    GError *error = NULL;
    GHashTable *map = NULL;

    GString *untagged = g_string_new(NULL);

    if (untagged_out != NULL)
        *untagged_out = untagged;
    if (module == NULL)
        return NULL;
    option = gsw_module_get_option(module, "Strong's Numbers");
    saved_option = g_strdup(option);
    if (option != NULL)
        gsw_module_set_option(module, "Strong's Numbers", "On");
    html = gsw_module_get_render_html(module, &error);
    if (html != NULL) {
        map = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, g_free);
        collect_translation_words(html, map, untagged);
    }
    if (saved_option != NULL)
        gsw_module_set_option(module, "Strong's Numbers", saved_option);
    else if (option != NULL)
        gsw_module_set_option(module, "Strong's Numbers", "Off");
    g_free(saved_option);
    g_free(html);
    g_clear_error(&error);
    return map;
}

static gchar *
current_translation_text(GswordStudyPanel *panel)
{
    GswordWindow *window = panel->window;
    GswModule *module = gsword_window_get_module(window);
    GError *error = NULL;
    gchar *text;

    if (module == NULL)
        return NULL;
    text = gsw_module_get_text(module, &error);
    g_clear_error(&error);
    if (text != NULL) {
        g_strstrip(text);
        if (*text == '\0')
            g_clear_pointer(&text, g_free);
    }
    return text;
}

static gchar *
build_interlinear_html(GswordStudyPanel *panel, const gchar *html,
                       const gchar *language)
{
    GRegex *regex;
    GMatchInfo *match = NULL;
    GString *table;
    GswordStrongLanguage strong_language = GSWORD_STRONG_LANGUAGE_UNKNOWN;
    GswordStrongKeyStyle lexicon_style = GSWORD_STRONG_KEY_STYLE_UNKNOWN;
    GswModule *lexicon_module = NULL;
    GHashTable *translation = NULL;
    GString *untagged = NULL;
    gchar *lexicon_name = NULL;
    guint rows = 0;

    if (html == NULL)
        return NULL;
    if (language != NULL && g_str_has_prefix(language, "he"))
        strong_language = GSWORD_STRONG_LANGUAGE_HEBREW;
    else if (language != NULL)
        strong_language = GSWORD_STRONG_LANGUAGE_GREEK;
    lexicon_name = gsword_study_panel_find_lexicon_for_language(panel, strong_language);
    if (lexicon_name != NULL) {
        GswManager *manager = gsword_window_get_manager(panel->window);

        if (manager != NULL)
            lexicon_module = gsw_manager_create_module(manager, lexicon_name);
        if (lexicon_module != NULL &&
            strong_language != GSWORD_STRONG_LANGUAGE_UNKNOWN &&
            !gsword_study_panel_module_matches_language(lexicon_module,
                                                        strong_language)) {
            g_clear_object(&lexicon_module);
        }
    }
    if (lexicon_module != NULL)
        lexicon_style = gsword_study_panel_detect_module_key_style(lexicon_module);
    translation = translation_word_map(panel, &untagged);
    if (translation != NULL && g_hash_table_size(translation) == 0)
        g_clear_pointer(&translation, g_hash_table_unref);
    regex = g_regex_new(
        "<span[^>]*class=\"gsw-word\"[^>]*>(.*?)</span>",
        G_REGEX_CASELESS | G_REGEX_DOTALL, 0, NULL);
    if (regex == NULL)
        return NULL;
    table = g_string_new(
        "<div class=\"gsword-interlinear-wrap\">"
        "<table class=\"gsword-interlinear\">"
        "<thead><tr><th>");
    g_string_append(table, _("Original"));
    g_string_append(table, "</th><th>");
    g_string_append(table, _("Strong's"));
    g_string_append(table, "</th><th>");
    g_string_append(table, _("Morphology"));
    if (lexicon_module != NULL) {
        g_string_append(table, "</th><th>");
        g_string_append(table, _("Lexicon"));
    }
    if (translation != NULL) {
        g_string_append(table, "</th><th>");
        g_string_append(table, _("Translation"));
    }
    g_string_append(table, "</th></tr></thead><tbody>");
    if (g_regex_match(regex, html, 0, &match)) {
        do {
            gchar *inner = g_match_info_fetch(match, 1);
            gchar *anchor = strstr(inner, "<a ");
            gchar *word_html = anchor != NULL
                             ? g_strndup(inner, (gsize)(anchor - inner))
                             : g_strdup(inner);
            gchar *word = gsword_html_to_text(word_html);
            gchar *strong = NULL;
            gchar *morph = NULL;

            g_strstrip(word);
            {
                const gchar *morph_start = strstr(
                    inner, "<span class=\"gsw-morph\">");

                if (morph_start != NULL) {
                    const gchar *value = morph_start + strlen(
                        "<span class=\"gsw-morph\">");
                    const gchar *end = strstr(value, "</span>");

                    if (end != NULL) {
                        gchar *morph_html = g_strndup(
                            value, (gsize)(end - value));

                        morph = gsword_html_to_text(morph_html);
                        g_strstrip(morph);
                        g_free(morph_html);
                    }
                }
            }
            if (anchor != NULL) {
                const gchar *href = strstr(
                    anchor, "href=\"gsword://strong/");

                if (href != NULL) {
                    const gchar *start = href + strlen(
                        "href=\"gsword://strong/");
                    const gchar *end = strchr(start, '"');

                    if (end != NULL)
                        strong = g_strndup(start, (gsize)(end - start));
                }
            }
            if (*word != '\0') {
                gchar *escaped_word = g_markup_escape_text(word, -1);

                g_string_append_printf(
                    table, "<tr><td class=\"il-word\" dir=\"auto\">%s</td>"
                    "<td class=\"il-strong\">",
                    escaped_word);
                if (strong != NULL && *strong != '\0') {
                    gchar *decoded = g_uri_unescape_string(strong, NULL);
                    gchar *escaped_strong = g_markup_escape_text(
                        decoded != NULL ? decoded : strong, -1);
                    gchar *escaped_href = g_uri_escape_string(
                        decoded != NULL ? decoded : strong, NULL, FALSE);

                    g_string_append_printf(
                        table,
                        "<a href=\"gsword://strong/%s\">%s</a>",
                        escaped_href, escaped_strong);
                    g_free(escaped_href);
                    g_free(escaped_strong);
                    g_free(decoded);
                }
                g_string_append(table, "</td><td class=\"il-morph\">");
                if (morph != NULL && *morph != '\0') {
                    gchar *escaped_morph = g_markup_escape_text(morph, -1);

                    g_string_append(table, escaped_morph);
                    g_free(escaped_morph);
                }
                g_string_append(table, "</td>");
                if (lexicon_module != NULL) {
                    gchar *gloss = strong_gloss(
                        lexicon_module, lexicon_style,
                        strong != NULL ? strong : NULL);

                    g_string_append(table, "<td class=\"il-gloss\">");
                    if (gloss != NULL) {
                        gchar *escaped_gloss = g_markup_escape_text(gloss, -1);

                        g_string_append(table, escaped_gloss);
                        g_free(escaped_gloss);
                    }
                    g_string_append(table, "</td>");
                    g_free(gloss);
                }
                if (translation != NULL) {
                    gchar *decoded = strong != NULL
                                   ? g_uri_unescape_string(strong, NULL)
                                   : NULL;
                    const gchar *translated = g_hash_table_lookup(
                        translation,
                        decoded != NULL ? decoded
                                        : (strong != NULL ? strong : ""));

                    g_string_append(table, "<td class=\"il-translation\">");
                    if (translated != NULL) {
                        gchar *escaped_translation = g_markup_escape_text(
                            translated, -1);

                        g_string_append(table, escaped_translation);
                        g_free(escaped_translation);
                    }
                    g_string_append(table, "</td>");
                    g_free(decoded);
                }
                g_string_append(table, "</tr>");
                rows++;
                g_free(escaped_word);
            }
            g_free(morph);
            g_free(strong);
            g_free(word);
            g_free(word_html);
            g_free(inner);
        } while (g_match_info_next(match, NULL));
    }
    g_match_info_free(match);
    g_regex_unref(regex);
    g_string_append(table, "</tbody></table></div>");
    if (untagged != NULL && untagged->len > 0) {
        gchar *full = current_translation_text(panel);

        if (full != NULL && *full != '\0') {
            gchar *escaped = g_markup_escape_text(full, -1);

            g_string_append(
                table,
                "<details class=\"gsword-interlinear-full\">"
                "<summary>");
            g_string_append(table, _("Full translation"));
            g_string_append(table, "</summary><p>");
            g_string_append(table, escaped);
            g_string_append(table, "</p></details>");
            g_free(escaped);
        }
        g_free(full);
    }
    g_string_free(untagged, TRUE);
    g_clear_pointer(&translation, g_hash_table_unref);
    g_clear_object(&lexicon_module);
    g_free(lexicon_name);
    if (rows == 0) {
        g_string_free(table, TRUE);
        return NULL;
    }
    return g_string_free(table, FALSE);
}

void
gsword_study_panel_update_original(GswordStudyPanel *panel)
{
    GswordReaderPage *reader;
    GswModuleInfo *info;
    GError *error = NULL;
    gchar *reference = NULL;
    gchar *html = NULL;
    gchar *title = NULL;

    if (panel == NULL || panel->original_view == NULL)
        return;
    if (panel->original_names == NULL)
        gsword_study_panel_refresh_originals(panel);
    if (panel->lexicon_original != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(panel->lexicon_original),
                                 panel->original_module != NULL);
    if (panel->original_interlinear != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(panel->original_interlinear),
                                 panel->original_module != NULL);
    if (panel->original_copy != NULL)
        gtk_widget_set_sensitive(GTK_WIDGET(panel->original_copy),
                                 panel->original_module != NULL);
    if (panel->original_action != NULL)
        gtk_widget_set_visible(GTK_WIDGET(panel->original_action),
                               panel->original_module == NULL);
    if (panel->original_module == NULL) {
        gsword_content_view_set_text(
            panel->original_view,
            _("No original-language Bible module is installed."));
        if (panel->original_context != NULL)
            gtk_label_set_text(panel->original_context, "");
        return;
    }

    reader = gsword_window_get_reader_page(panel->window);
    reference = reader != NULL
              ? gsword_reader_page_current_storage_key(reader)
              : g_strdup(gsword_window_current_reference(panel->window));
    if (reference == NULL || *reference == '\0') {
        g_free(reference);
        return;
    }
    if (!gsw_module_set_key_text(panel->original_module, reference, &error)) {
        gsword_content_view_set_text(
            panel->original_view,
            _("This verse is not available in the original-language module."));
        g_clear_error(&error);
        g_free(reference);
        return;
    }
    html = gsw_module_get_render_html(panel->original_module, &error);
    info = gsw_module_get_info(panel->original_module);
    title = g_strdup_printf("%s — %s",
                            panel->original_name != NULL
                            ? panel->original_name : _("Original text"),
                            reference);
    if (panel->original_context != NULL)
        gtk_label_set_text(panel->original_context, title);
    if (html != NULL && *html != '\0') {
        gchar *display = NULL;

        if (panel->original_interlinear_active) {
            display = build_interlinear_html(panel, html,
                                             panel->original_language);
            if (display == NULL) {
                gsword_content_view_set_text(
                    panel->original_view,
                    _("No word-level data for this verse."));
                g_clear_error(&error);
                g_free(title);
                g_free(html);
                g_free(reference);
                return;
            }
        }
        gsword_content_view_set_module_html_with_language(
            panel->original_view,
            panel->original_name != NULL ? panel->original_name : "Original",
            title, display != NULL ? display : html,
            panel->original_language != NULL
            ? panel->original_language
            : (info != NULL ? gsw_module_info_get_language(info) : NULL));
        g_free(display);
    } else {
        gsword_content_view_set_text(
            panel->original_view,
            _("No original text for this verse."));
    }
    g_clear_error(&error);
    g_free(title);
    g_free(html);
    g_free(reference);
}

void
gsword_study_panel_refresh_originals(GswordStudyPanel *panel)
{
    GswManager *manager;
    GPtrArray *infos;
    GtkStringList *names;
    gchar *selected_name = NULL;
    guint selected = 0;
    guint count = 0;
    gboolean found = FALSE;

    if (panel == NULL || panel->original_selector == NULL)
        return;
    manager = gsword_window_get_manager(panel->window);
    if (manager == NULL)
        return;
    infos = gsw_manager_get_module_infos(manager);
    names = gtk_string_list_new(NULL);
    for (guint i = 0; i < infos->len; i++) {
        GswModuleInfo *info = g_ptr_array_index(infos, i);
        gchar *language = NULL;

        if (!module_info_is_original_language(info, &language))
            continue;
        g_free(language);
        gtk_string_list_append(names, gsw_module_info_get_name(info));
        if (panel->original_name != NULL &&
            g_strcmp0(panel->original_name,
                      gsw_module_info_get_name(info)) == 0) {
            selected = count;
            found = TRUE;
        }
        count++;
    }
    g_ptr_array_unref(infos);
    g_clear_object(&panel->original_names);
    panel->original_names = names;
    gtk_drop_down_set_model(panel->original_selector, G_LIST_MODEL(names));
    if (count > 0) {
        if (!found)
            selected = 0;
        gtk_drop_down_set_selected(panel->original_selector, selected);
        selected_name = g_strdup(gtk_string_list_get_string(names, selected));
        if (selected_name != NULL &&
            g_strcmp0(selected_name, panel->original_name) != 0)
            gsword_study_panel_apply_original_module(panel, selected_name, FALSE);
        g_free(selected_name);
    } else {
        gtk_drop_down_set_selected(panel->original_selector,
                                   GTK_INVALID_LIST_POSITION);
        g_clear_object(&panel->original_module);
        g_clear_pointer(&panel->original_name, g_free);
        g_clear_pointer(&panel->original_language, g_free);
    }
    gsword_study_panel_update_original(panel);
}
