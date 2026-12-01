/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-crossref.c: scripture cross-reference parsing
 *
 * This file is part of gsword.
 */

#include "gsword-crossref.h"
#include "gsword-html-sanitizer.h"
#include "gsword-reference-parser.h"

#include <string.h>

static gchar *
crossref_book_from_reference(const gchar *reference)
{
    const gchar *colon;
    const gchar *end;

    if (reference == NULL)
        return NULL;
    colon = strchr(reference, ':');
    if (colon == NULL)
        return NULL;
    end = colon;
    while (end > reference && g_ascii_isspace(end[-1]))
        end--;
    while (end > reference && g_ascii_isdigit(end[-1]))
        end--;
    while (end > reference && g_ascii_isspace(end[-1]))
        end--;
    if (end == reference)
        return NULL;
    return g_strndup(reference, (gsize)(end - reference));
}

static GPtrArray *
expand_crossref_segment(const gchar *segment, const gchar *locale,
                        const gchar *versification)
{
    GPtrArray *result = g_ptr_array_new_with_free_func(g_free);
    gchar **parts = g_strsplit(segment, ",", -1);
    gchar *last_book = NULL;
    gint last_chapter = 0;

    for (guint i = 0; parts[i] != NULL; i++) {
        gchar *token = g_strstrip(parts[i]);
        GswordReference parsed;
        gchar *candidate = NULL;

        if (*token == '\0')
            continue;
        if (gsword_reference_parse(token, locale, versification, &parsed,
                                   NULL)) {
            gchar *book = crossref_book_from_reference(token);

            g_ptr_array_add(result, g_strdup(token));
            if (book != NULL) {
                g_free(last_book);
                last_book = book;
            }
            last_chapter = parsed.chapter;
            gsword_reference_clear(&parsed);
            continue;
        }

        if (last_book == NULL) {
            g_ptr_array_add(result, g_strdup(token));
            continue;
        }
        if (strchr(token, ':') != NULL)
            candidate = g_strdup_printf("%s %s", last_book, token);
        else if (last_chapter > 0)
            candidate = g_strdup_printf("%s %d:%s", last_book, last_chapter,
                                        token);
        if (candidate != NULL &&
            gsword_reference_parse(candidate, locale, versification, &parsed,
                                   NULL)) {
            g_ptr_array_add(result, candidate);
            last_chapter = parsed.chapter;
            gsword_reference_clear(&parsed);
        } else {
            g_free(candidate);
            g_ptr_array_add(result, g_strdup(token));
        }
    }
    g_free(last_book);
    g_strfreev(parts);
    return result;
}

static gchar *
crossref_reference_key(GswModule *module, const gchar *reference)
{
    GswModuleInfo *info;
    GswordReference parsed;
    const gchar *locale;
    const gchar *versification;
    gchar *result;

    if (module == NULL || reference == NULL)
        return NULL;
    info = gsw_module_get_info(module);
    locale = info != NULL ? gsw_module_info_get_language(info) : NULL;
    versification = info != NULL ? gsw_module_info_get_versification(info)
                                 : NULL;
    if (locale == NULL || *locale == '\0')
        locale = "en";
    if (!gsword_reference_parse(reference, locale, versification, &parsed,
                                NULL))
        return g_strdup(reference);

    if (parsed.verse_end > parsed.verse) {
        const gchar *dot = strrchr(parsed.osis, '.');

        if (dot != NULL) {
            gchar *prefix = g_strndup(parsed.osis,
                                      (gsize)(dot - parsed.osis + 1));
            gchar *end = g_strdup_printf("%s%d", prefix, parsed.verse_end);

            result = g_strdup_printf("%s-%s", parsed.osis, end);
            g_free(end);
            g_free(prefix);
        } else {
            result = g_strdup(parsed.osis);
        }
    } else {
        result = g_strdup(parsed.osis);
    }
    gsword_reference_clear(&parsed);
    return result;
}

void
gsword_crossref_free(gpointer data)
{
    GswordCrossref *item = data;

    if (item == NULL)
        return;
    g_free(item->display);
    g_free(item->osis);
    g_free(item);
}

GPtrArray *
gsword_crossref_collect(GswModule *module, GError **error)
{
    GPtrArray *result;
    GPtrArray *keys;
    GHashTable *seen;
    GswModuleInfo *info;
    const gchar *locale;
    const gchar *versification;

    result = g_ptr_array_new_with_free_func(gsword_crossref_free);
    if (module == NULL)
        return result;
    info = gsw_module_get_info(module);
    locale = info != NULL ? gsw_module_info_get_language(info) : NULL;
    versification = info != NULL ? gsw_module_info_get_versification(info)
                                 : NULL;
    if (locale == NULL || *locale == '\0')
        locale = "en";
    keys = gsw_module_get_entry_attribute_keys(module, "Crossref", "body",
                                               error);
    seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    if (keys != NULL) {
        for (guint i = 0; i < keys->len; i++) {
            const gchar *key = g_ptr_array_index(keys, i);
            gchar *value = gsw_module_get_entry_attribute(
                module, "Crossref", "body", key, error);

            if (value != NULL) {
                gchar **parts = g_strsplit(value, ";", -1);

                for (guint j = 0; parts[j] != NULL; j++) {
                    gchar *segment = g_strstrip(parts[j]);
                    GPtrArray *expanded;

                    if (*segment == '\0')
                        continue;
                    expanded = expand_crossref_segment(
                        segment, locale, versification);
                    for (guint k = 0; k < expanded->len; k++) {
                        const gchar *reference = g_ptr_array_index(
                            expanded, k);
                        GswordCrossref *item;

                        if (g_hash_table_contains(seen, reference))
                            continue;
                        g_hash_table_add(seen, g_strdup(reference));
                        item = g_new0(GswordCrossref, 1);
                        item->display = g_strdup(reference);
                        item->osis = crossref_reference_key(module, reference);
                        g_ptr_array_add(result, item);
                    }
                    g_ptr_array_unref(expanded);
                }
                g_strfreev(parts);
                g_free(value);
            }
        }
        g_ptr_array_unref(keys);
    }
    g_hash_table_unref(seen);
    g_clear_error(error);
    return result;
}

gchar *
gsword_crossref_preview_text(GswModule *module, const gchar *reference)
{
    GError *error = NULL;
    const gchar *dash = reference != NULL ? strchr(reference, '-') : NULL;
    gchar *lookup = dash != NULL
                  ? g_strndup(reference, (gsize)(dash - reference))
                  : g_strdup(reference);
    gchar *text = NULL;

    if (module == NULL || lookup == NULL)
        goto out;
    if (!gsw_module_set_key_text(module, lookup, &error))
        goto out;
    text = gsw_module_get_text(module, &error);
    if (text != NULL && *text != '\0')
        goto out;
    g_clear_pointer(&text, g_free);
    g_clear_error(&error);
    text = gsw_module_get_render_html(module, &error);
    if (text != NULL) {
        gchar *plain = gsword_html_to_text(text);

        g_free(text);
        text = plain;
    }
out:
    g_clear_error(&error);
    g_free(lookup);
    return text;
}
