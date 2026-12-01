/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-parser.c: shared HTML token parsing helpers
 *
 * This file is part of gsword.
 */

#include "gsword-html-parser.h"

#include <string.h>

gboolean
gsword_html_is_name_char(gchar c)
{
    return g_ascii_isalnum(c) || c == '-' || c == '_' || c == ':';
}

const gchar *
gsword_html_find_tag_end(const gchar *p)
{
    gchar quote = '\0';

    for (const gchar *q = p; *q != '\0'; q++) {
        if (quote != '\0') {
            if (*q == quote)
                quote = '\0';
        } else if (*q == '"' || *q == '\'') {
            quote = *q;
        } else if (*q == '>') {
            return q;
        }
    }
    return NULL;
}

gboolean
gsword_html_parse_tag(const gchar *start, const gchar *end,
                      GswordHtmlTag *tag)
{
    const gchar *p = start;
    const gchar *name_start;
    const gchar *attrs_end;

    memset(tag, 0, sizeof(*tag));
    while (p < end && g_ascii_isspace(*p))
        p++;
    if (p >= end)
        return FALSE;

    if (*p == '/') {
        tag->closing = TRUE;
        p++;
        while (p < end && g_ascii_isspace(*p))
            p++;
    }

    name_start = p;
    while (p < end && gsword_html_is_name_char(*p))
        p++;
    if (p == name_start)
        return FALSE;
    tag->name = g_strndup(name_start, (gsize)(p - name_start));
    for (gchar *q = tag->name; *q != '\0'; q++)
        *q = g_ascii_tolower(*q);

    attrs_end = end;
    while (attrs_end > p && g_ascii_isspace(attrs_end[-1]))
        attrs_end--;
    if (!tag->closing && attrs_end > p && attrs_end[-1] == '/') {
        tag->self_closing = TRUE;
        attrs_end--;
        while (attrs_end > p && g_ascii_isspace(attrs_end[-1]))
            attrs_end--;
    }
    tag->attrs = g_strndup(p, (gsize)(attrs_end - p));
    return TRUE;
}

void
gsword_html_tag_clear(GswordHtmlTag *tag)
{
    g_free(tag->name);
    g_free(tag->attrs);
    memset(tag, 0, sizeof(*tag));
}

gchar *
gsword_html_find_attr(const gchar *attrs, const gchar *wanted)
{
    const gchar *p = attrs;

    while (p != NULL && *p != '\0') {
        const gchar *name_start;
        const gchar *value = NULL;
        gsize value_len = 0;
        gchar *name;

        while (*p != '\0' && (g_ascii_isspace(*p) || *p == '/'))
            p++;
        if (*p == '\0')
            break;

        name_start = p;
        while (*p != '\0' && gsword_html_is_name_char(*p))
            p++;
        if (p == name_start) {
            p++;
            continue;
        }

        name = g_strndup(name_start, (gsize)(p - name_start));
        for (gchar *q = name; *q != '\0'; q++)
            *q = g_ascii_tolower(*q);

        while (*p != '\0' && g_ascii_isspace(*p))
            p++;
        if (*p == '=') {
            p++;
            while (*p != '\0' && g_ascii_isspace(*p))
                p++;
            if (*p == '"' || *p == '\'') {
                gchar quote = *p++;

                value = p;
                while (*p != '\0' && *p != quote)
                    p++;
                value_len = (gsize)(p - value);
                if (*p == quote)
                    p++;
            } else {
                value = p;
                while (*p != '\0' && !g_ascii_isspace(*p))
                    p++;
                value_len = (gsize)(p - value);
            }
        }

        if (g_strcmp0(name, wanted) == 0 && value != NULL) {
            gchar *result = g_strndup(value, value_len);

            g_free(name);
            return result;
        }
        g_free(name);
    }
    return NULL;
}

const gchar *
gsword_html_skip_element_content(const gchar *p, const gchar *name)
{
    gsize name_len = strlen(name);

    while (*p != '\0') {
        if (p[0] == '<' && p[1] == '/') {
            const gchar *q = p + 2;

            while (*q != '\0' && g_ascii_isspace(*q))
                q++;
            if (g_ascii_strncasecmp(q, name, name_len) == 0) {
                const gchar *after = q + name_len;

                if (*after == '>' || g_ascii_isspace(*after)) {
                    const gchar *end = strchr(after, '>');

                    return end != NULL ? end + 1 : after;
                }
            }
        }
        p++;
    }
    return p;
}

gboolean
gsword_html_decode_entity_at(const gchar *p, gchar **replacement,
                             gsize *consumed)
{
    const gchar *semi;
    gsize body_len;

    if (p == NULL || p[0] != '&')
        return FALSE;

    semi = strchr(p, ';');
    if (semi == NULL || (gsize)(semi - p) > 32)
        return FALSE;

    body_len = (gsize)(semi - p - 1);
    if (body_len == 0 || body_len > 20)
        return FALSE;

    if (p[1] == '#') {
        gchar *number = g_strndup(p + 2, body_len - 1);
        guint64 code;
        gboolean hex = number[0] == 'x' || number[0] == 'X';
        gchar *endptr = NULL;

        code = g_ascii_strtoull(number + (hex ? 1 : 0), &endptr,
                                hex ? 16 : 10);
        g_free(number);
        if (endptr == NULL || *endptr != '\0' || code == 0 ||
            code > 0x10ffff)
            return FALSE;
        if (code >= 0xd800 && code <= 0xdfff)
            return FALSE;

        if (replacement != NULL) {
            gchar utf8[8] = { 0 };
            gint len = g_unichar_to_utf8((gunichar)code, utf8);

            *replacement = g_strndup(utf8, (gsize)len);
        }
        if (consumed != NULL)
            *consumed = (gsize)(semi - p + 1);
        return TRUE;
    }

    {
        static const struct {
            const gchar *name;
            const gchar *value;
        } entities[] = {
            { "amp", "&" },
            { "apos", "'" },
            { "copy", "\xc2\xa9" },
            { "gt", ">" },
            { "hellip", "\xe2\x80\xa6" },
            { "ldquo", "\xe2\x80\x9c" },
            { "lsquo", "\xe2\x80\x98" },
            { "lt", "<" },
            { "mdash", "\xe2\x80\x94" },
            { "nbsp", "\xc2\xa0" },
            { "ndash", "\xe2\x80\x93" },
            { "quot", "\"" },
            { "rdquo", "\xe2\x80\x9d" },
            { "reg", "\xc2\xae" },
            { "rsquo", "\xe2\x80\x99" },
            { "trade", "\xe2\x84\xa2" },
        };

        for (guint i = 0; i < G_N_ELEMENTS(entities); i++) {
            if (strlen(entities[i].name) == body_len &&
                g_ascii_strncasecmp(p + 1, entities[i].name, body_len) == 0) {
                if (replacement != NULL)
                    *replacement = g_strdup(entities[i].value);
                if (consumed != NULL)
                    *consumed = (gsize)(semi - p + 1);
                return TRUE;
            }
        }
    }

    return FALSE;
}

gboolean
gsword_html_stack_contains(GPtrArray *stack, const gchar *name)
{
    for (guint i = 0; i < stack->len; i++) {
        if (g_strcmp0(g_ptr_array_index(stack, i), name) == 0)
            return TRUE;
    }
    return FALSE;
}
