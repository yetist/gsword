/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-strong.c: Strong's tag parsing and lexicon key candidates
 *
 * This file is part of gsword.
 */

#include "gsword-strong.h"

#include <string.h>

static const gchar *
skip_spaces(const gchar *p)
{
    while (p != NULL && *p != '\0' && g_ascii_isspace(*p))
        p++;
    return p;
}

gboolean
gsword_strong_tag_parse(const gchar *text, GswordStrongTag *tag)
{
    const gchar *p;
    const gchar *digits_start;
    gchar *digits;
    gchar *number;
    gsize length;
    gboolean greek = FALSE;
    gboolean hebrew = FALSE;

    g_return_val_if_fail(tag != NULL, FALSE);
    memset(tag, 0, sizeof(*tag));
    if (text == NULL)
        return FALSE;

    p = skip_spaces(text);
    if (*p == '{')
        p = skip_spaces(p + 1);
    if (g_ascii_strncasecmp(p, "strong:", 7) == 0)
        p = skip_spaces(p + 7);
    if (*p == '{')
        p = skip_spaces(p + 1);

    if (*p == 'G' || *p == 'g') {
        greek = TRUE;
        p++;
    } else if (*p == 'H' || *p == 'h') {
        hebrew = TRUE;
        p++;
    }

    digits_start = p;
    while (*p != '\0' && g_ascii_isdigit(*p))
        p++;
    if (p == digits_start)
        return FALSE;
    length = (gsize)(p - digits_start);
    digits = g_strndup(digits_start, length);

    number = g_strdup(digits);
    {
        gchar *first = number;

        while (*first == '0' && first[1] != '\0')
            first++;
        if (first != number)
            memmove(number, first, strlen(first) + 1);
    }
    if (*number == '\0') {
        g_free(digits);
        g_free(number);
        return FALSE;
    }
    if (g_ascii_strtoull(number, NULL, 10) == 0) {
        g_free(digits);
        g_free(number);
        return FALSE;
    }

    if (greek)
        tag->language = GSWORD_STRONG_LANGUAGE_GREEK;
    else if (hebrew)
        tag->language = GSWORD_STRONG_LANGUAGE_HEBREW;
    else
        tag->language = GSWORD_STRONG_LANGUAGE_UNKNOWN;

    if (greek)
        tag->canonical = g_strconcat("G", number, NULL);
    else if (hebrew)
        tag->canonical = g_strconcat("H", number, NULL);
    else
        tag->canonical = g_strdup(number);
    if (greek || hebrew)
        tag->original = g_strconcat(greek ? "G" : "H", digits, NULL);
    else
        tag->original = g_strdup(digits);
    tag->number = number;
    g_free(digits);
    return TRUE;
}

void
gsword_strong_tag_clear(GswordStrongTag *tag)
{
    if (tag == NULL)
        return;
    g_clear_pointer(&tag->original, g_free);
    g_clear_pointer(&tag->canonical, g_free);
    g_clear_pointer(&tag->number, g_free);
    tag->language = GSWORD_STRONG_LANGUAGE_UNKNOWN;
}

static void
add_candidate(GPtrArray *candidates, GHashTable *seen, const gchar *value)
{
    if (value == NULL || *value == '\0')
        return;
    if (g_hash_table_contains(seen, value))
        return;
    g_hash_table_add(seen, g_strdup(value));
    g_ptr_array_add(candidates, g_strdup(value));
}

static void
add_prefixed_candidates(GPtrArray *candidates, GHashTable *seen,
                        const gchar *prefix, const gchar *number)
{
    gchar *value;

    value = g_strconcat(prefix, number, NULL);
    add_candidate(candidates, seen, value);
    g_free(value);

    value = g_strdup_printf("%s%04u", prefix, (guint)g_ascii_strtoull(number,
                                                                      NULL, 10));
    add_candidate(candidates, seen, value);
    g_free(value);

    value = g_strdup_printf("%s%05u", prefix, (guint)g_ascii_strtoull(number,
                                                                      NULL, 10));
    add_candidate(candidates, seen, value);
    g_free(value);
}

GPtrArray *
gsword_strong_tag_candidates(const GswordStrongTag *tag,
                             GswordStrongKeyStyle style)
{
    GPtrArray *candidates;
    GHashTable *seen;
    gchar *value4;
    gchar *value5;
    guint number;

    g_return_val_if_fail(tag != NULL, NULL);
    candidates = g_ptr_array_new_with_free_func(g_free);
    seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
    number = (guint)g_ascii_strtoull(tag->number, NULL, 10);

    value4 = g_strdup_printf("%04u", number);
    value5 = g_strdup_printf("%05u", number);
    if (style == GSWORD_STRONG_KEY_STYLE_NUMERIC) {
        add_candidate(candidates, seen, tag->number);
        add_candidate(candidates, seen, value4);
        add_candidate(candidates, seen, value5);
        add_candidate(candidates, seen, tag->original);
        add_candidate(candidates, seen, tag->canonical);
    } else if (style == GSWORD_STRONG_KEY_STYLE_PREFIXED) {
        add_candidate(candidates, seen, tag->canonical);
        add_candidate(candidates, seen, tag->original);
        if (tag->language == GSWORD_STRONG_LANGUAGE_GREEK)
            add_prefixed_candidates(candidates, seen, "G", tag->number);
        else if (tag->language == GSWORD_STRONG_LANGUAGE_HEBREW)
            add_prefixed_candidates(candidates, seen, "H", tag->number);
        else {
            add_prefixed_candidates(candidates, seen, "G", tag->number);
            add_prefixed_candidates(candidates, seen, "H", tag->number);
        }
        add_candidate(candidates, seen, tag->number);
        add_candidate(candidates, seen, value4);
        add_candidate(candidates, seen, value5);
    } else {
        add_candidate(candidates, seen, tag->original);
        add_candidate(candidates, seen, tag->canonical);
        add_candidate(candidates, seen, tag->number);
        add_candidate(candidates, seen, value4);
        add_candidate(candidates, seen, value5);
        if (tag->language != GSWORD_STRONG_LANGUAGE_HEBREW)
            add_prefixed_candidates(candidates, seen, "G", tag->number);
        if (tag->language != GSWORD_STRONG_LANGUAGE_GREEK)
            add_prefixed_candidates(candidates, seen, "H", tag->number);
    }

    g_free(value4);
    g_free(value5);
    g_hash_table_unref(seen);
    return candidates;
}

const gchar *
gsword_strong_language_name(GswordStrongLanguage language)
{
    if (language == GSWORD_STRONG_LANGUAGE_GREEK)
        return "Greek";
    if (language == GSWORD_STRONG_LANGUAGE_HEBREW)
        return "Hebrew";
    if (language == (GSWORD_STRONG_LANGUAGE_GREEK |
                     GSWORD_STRONG_LANGUAGE_HEBREW))
        return "Greek/Hebrew";
    return "unknown";
}
