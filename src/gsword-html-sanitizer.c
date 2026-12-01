/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-sanitizer.c: sanitize SWORD module HTML
 */

#include "gsword-html-sanitizer.h"
#include "gsword-html-parser.h"

#include <string.h>

typedef struct {
    const gchar *name;
    gboolean void_tag;
    gboolean block;
    gboolean skip_content;
} TagSpec;

static const TagSpec tag_specs[] = {
    { "a", FALSE, FALSE, FALSE },
    { "b", FALSE, FALSE, FALSE },
    { "blockquote", FALSE, TRUE, FALSE },
    { "br", TRUE, FALSE, FALSE },
    { "caption", FALSE, FALSE, FALSE },
    { "code", FALSE, FALSE, FALSE },
    { "dd", FALSE, TRUE, FALSE },
    { "del", FALSE, FALSE, FALSE },
    { "details", FALSE, TRUE, FALSE },
    { "div", FALSE, TRUE, FALSE },
    { "dl", FALSE, TRUE, FALSE },
    { "dt", FALSE, TRUE, FALSE },
    { "em", FALSE, FALSE, FALSE },
    { "h1", FALSE, TRUE, FALSE },
    { "h2", FALSE, TRUE, FALSE },
    { "h3", FALSE, TRUE, FALSE },
    { "h4", FALSE, TRUE, FALSE },
    { "h5", FALSE, TRUE, FALSE },
    { "h6", FALSE, TRUE, FALSE },
    { "hr", TRUE, FALSE, FALSE },
    { "i", FALSE, FALSE, FALSE },
    { "img", TRUE, FALSE, FALSE },
    { "ins", FALSE, FALSE, FALSE },
    { "li", FALSE, TRUE, FALSE },
    { "ol", FALSE, TRUE, FALSE },
    { "p", FALSE, TRUE, FALSE },
    { "pre", FALSE, TRUE, FALSE },
    { "q", FALSE, FALSE, FALSE },
    { "s", FALSE, FALSE, FALSE },
    { "small", FALSE, FALSE, FALSE },
    { "span", FALSE, FALSE, FALSE },
    { "strong", FALSE, FALSE, FALSE },
    { "sub", FALSE, FALSE, FALSE },
    { "summary", FALSE, TRUE, FALSE },
    { "sup", FALSE, FALSE, FALSE },
    { "table", FALSE, TRUE, FALSE },
    { "tbody", FALSE, TRUE, FALSE },
    { "td", FALSE, FALSE, FALSE },
    { "tfoot", FALSE, TRUE, FALSE },
    { "th", FALSE, FALSE, FALSE },
    { "thead", FALSE, TRUE, FALSE },
    { "tr", FALSE, TRUE, FALSE },
    { "u", FALSE, FALSE, FALSE },
    { "ul", FALSE, TRUE, FALSE },

    /* Content of these elements is never kept. */
    { "applet", FALSE, FALSE, TRUE },
    { "embed", FALSE, FALSE, TRUE },
    { "iframe", FALSE, FALSE, TRUE },
    { "math", FALSE, FALSE, TRUE },
    { "noscript", FALSE, FALSE, TRUE },
    { "object", FALSE, FALSE, TRUE },
    { "script", FALSE, FALSE, TRUE },
    { "style", FALSE, FALSE, TRUE },
    { "svg", FALSE, FALSE, TRUE },
    { "template", FALSE, FALSE, TRUE },
};

static const TagSpec *
find_tag_spec(const gchar *name)
{
    for (guint i = 0; i < G_N_ELEMENTS(tag_specs); i++) {
        if (g_strcmp0(tag_specs[i].name, name) == 0)
            return &tag_specs[i];
    }
    return NULL;
}

static gchar *
decode_entities(const gchar *text)
{
    GString *out = g_string_new(NULL);

    for (const gchar *p = text; *p != '\0'; p++) {
        gchar *replacement = NULL;
        gsize consumed = 0;

        if (gsword_html_decode_entity_at(p, &replacement, &consumed)) {
            g_string_append(out, replacement);
            g_free(replacement);
            p += consumed - 1;
        } else {
            g_string_append_c(out, *p);
        }
    }
    return g_string_free(out, FALSE);
}

static void
append_escaped_text(GString *out, const gchar *text, gsize length)
{
    for (gsize i = 0; i < length; i++) {
        if (text[i] == '&') {
            gsize consumed = 0;

            if (gsword_html_decode_entity_at(text + i, NULL, &consumed)) {
                g_string_append_len(out, text + i, (gssize)consumed);
                i += consumed - 1;
            } else {
                g_string_append(out, "&amp;");
            }
        } else if (text[i] == '<') {
            g_string_append(out, "&lt;");
        } else if (text[i] == '>') {
            g_string_append(out, "&gt;");
        } else {
            g_string_append_c(out, text[i]);
        }
    }
}

gboolean
gsword_html_url_is_allowed(const gchar *url, gboolean for_image)
{
    gchar *trimmed;
    const gchar *colon;
    const gchar *slash;
    gchar *scheme;
    gboolean allowed = FALSE;

    if (url == NULL)
        return FALSE;

    trimmed = g_strdup(url);
    g_strstrip(trimmed);
    if (*trimmed == '\0')
        goto out;

    for (const gchar *p = trimmed; *p != '\0'; p++) {
        if (g_ascii_iscntrl(*p) || *p == '\\')
            goto out;
    }

    if (trimmed[0] == '#') {
        allowed = TRUE;
        goto out;
    }

    /* Protocol-relative URLs point to a remote host. */
    if (g_str_has_prefix(trimmed, "//"))
        goto out;

    if (trimmed[0] == '/') {
        allowed = TRUE;
        goto out;
    }

    colon = strchr(trimmed, ':');
    slash = strchr(trimmed, '/');
    if (colon == NULL || (slash != NULL && slash < colon)) {
        allowed = TRUE;
        goto out;
    }

    scheme = g_ascii_strdown(trimmed, (gssize)(colon - trimmed));
    if (g_strcmp0(scheme, "gsword") == 0) {
        allowed = TRUE;
    } else if (for_image && g_strcmp0(scheme, "data") == 0) {
        gchar *lower = g_ascii_strdown(trimmed, -1);

        allowed = g_str_has_prefix(lower, "data:image/png;base64,") ||
                  g_str_has_prefix(lower, "data:image/jpeg;base64,") ||
                  g_str_has_prefix(lower, "data:image/gif;base64,") ||
                  g_str_has_prefix(lower, "data:image/webp;base64,");
        g_free(lower);
    }
    g_free(scheme);

out:
    g_free(trimmed);
    return allowed;
}

static gboolean
attr_is_allowed(const gchar *tag, const gchar *name)
{
    if (g_str_has_prefix(name, "on"))
        return FALSE;

    if (g_strcmp0(name, "class") == 0 ||
        g_strcmp0(name, "dir") == 0 ||
        g_strcmp0(name, "id") == 0 ||
        g_strcmp0(name, "lang") == 0 ||
        g_strcmp0(name, "title") == 0)
        return TRUE;

    if (g_strcmp0(tag, "a") == 0 && g_strcmp0(name, "href") == 0)
        return TRUE;
    if (g_strcmp0(tag, "details") == 0 && g_strcmp0(name, "open") == 0)
        return TRUE;
    if (g_strcmp0(tag, "img") == 0 &&
        (g_strcmp0(name, "alt") == 0 ||
         g_strcmp0(name, "height") == 0 ||
         g_strcmp0(name, "src") == 0 ||
         g_strcmp0(name, "width") == 0))
        return TRUE;
    if ((g_strcmp0(tag, "td") == 0 || g_strcmp0(tag, "th") == 0) &&
        (g_strcmp0(name, "colspan") == 0 ||
         g_strcmp0(name, "rowspan") == 0))
        return TRUE;

    return FALSE;
}

static gboolean
is_safe_id(const gchar *value)
{
    if (value == NULL || *value == '\0')
        return FALSE;
    if (!g_ascii_isalpha(value[0]) && value[0] != '_')
        return FALSE;
    for (const gchar *p = value + 1; *p != '\0'; p++) {
        if (!g_ascii_isalnum(*p) && *p != '-' && *p != '_' && *p != ':' &&
            *p != '.')
            return FALSE;
    }
    return TRUE;
}

static gboolean
is_digits(const gchar *value)
{
    if (value == NULL || *value == '\0')
        return FALSE;
    for (const gchar *p = value; *p != '\0'; p++) {
        if (!g_ascii_isdigit(*p))
            return FALSE;
    }
    return TRUE;
}

static gchar *
clean_attr_value(const gchar *tag, const gchar *name,
                 const gchar *value, gsize length)
{
    gchar *raw;
    gchar *decoded;

    if (value == NULL)
        return NULL;

    raw = g_strndup(value, length);
    decoded = decode_entities(raw);
    g_free(raw);

    if (g_strcmp0(name, "href") == 0 || g_strcmp0(name, "src") == 0) {
        if (!gsword_html_url_is_allowed(decoded, g_strcmp0(tag, "img") == 0)) {
            g_free(decoded);
            return NULL;
        }
        return decoded;
    }

    if (g_strcmp0(name, "dir") == 0) {
        if (g_ascii_strcasecmp(decoded, "ltr") != 0 &&
            g_ascii_strcasecmp(decoded, "rtl") != 0 &&
            g_ascii_strcasecmp(decoded, "auto") != 0) {
            g_free(decoded);
            return NULL;
        }
        return decoded;
    }

    if (g_strcmp0(name, "id") == 0) {
        if (!is_safe_id(decoded)) {
            g_free(decoded);
            return NULL;
        }
        return decoded;
    }

    if (g_strcmp0(name, "width") == 0 ||
        g_strcmp0(name, "height") == 0 ||
        g_strcmp0(name, "colspan") == 0 ||
        g_strcmp0(name, "rowspan") == 0) {
        if (!is_digits(decoded)) {
            g_free(decoded);
            return NULL;
        }
        return decoded;
    }

    if (g_strcmp0(name, "class") == 0) {
        GString *filtered = g_string_new(NULL);

        for (const gchar *p = decoded; *p != '\0'; p++) {
            if (g_ascii_isalnum(*p) || *p == ' ' || *p == '-' || *p == '_')
                g_string_append_c(filtered, *p);
        }
        g_free(decoded);
        if (filtered->len == 0) {
            g_string_free(filtered, TRUE);
            return NULL;
        }
        return g_string_free(filtered, FALSE);
    }

    return decoded;
}

static void
append_attrs(GString *out, const gchar *tag, const gchar *attrs)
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

        if (attr_is_allowed(tag, name)) {
            gchar *clean = clean_attr_value(tag, name, value, value_len);

            if (value == NULL && g_strcmp0(tag, "details") == 0 &&
                g_strcmp0(name, "open") == 0) {
                g_string_append(out, " open");
            } else if (clean != NULL) {
                gchar *escaped = g_markup_escape_text(clean, -1);

                g_string_append_c(out, ' ');
                g_string_append(out, name);
                g_string_append(out, "=\"");
                g_string_append(out, escaped);
                g_string_append_c(out, '"');
                g_free(escaped);
                g_free(clean);
            }
        }
        g_free(name);
    }
}

static void
close_stack_until(GString *out, GPtrArray *stack, const gchar *name)
{
    while (stack->len > 0) {
        gchar *top = g_ptr_array_steal_index(stack, stack->len - 1);
        gboolean done = g_strcmp0(top, name) == 0;

        g_string_append(out, "</");
        g_string_append(out, top);
        g_string_append_c(out, '>');
        g_free(top);
        if (done)
            break;
    }
}

gchar *
gsword_html_sanitize(const gchar *html)
{
    GString *out;
    GPtrArray *stack;
    const gchar *p;

    if (html == NULL)
        return g_strdup("");

    out = g_string_new(NULL);
    stack = g_ptr_array_new_with_free_func(g_free);
    p = html;

    while (*p != '\0') {
        const gchar *end;
        GswordHtmlTag tag;
        const TagSpec *spec;

        if (*p != '<') {
            const gchar *lt = strchr(p, '<');

            if (lt == NULL)
                lt = p + strlen(p);
            append_escaped_text(out, p, (gsize)(lt - p));
            p = lt;
            continue;
        }

        if (g_str_has_prefix(p, "<!--")) {
            const gchar *comment_end = g_strstr_len(p + 4, -1, "-->");

            p = comment_end != NULL ? comment_end + 3 : p + strlen(p);
            continue;
        }

        if (g_str_has_prefix(p, "<!") || g_str_has_prefix(p, "<?")) {
            const gchar *decl_end = strchr(p, '>');

            p = decl_end != NULL ? decl_end + 1 : p + strlen(p);
            continue;
        }

        end = gsword_html_find_tag_end(p + 1);
        if (end == NULL) {
            append_escaped_text(out, p, strlen(p));
            break;
        }

        if (!gsword_html_parse_tag(p + 1, end, &tag)) {
            append_escaped_text(out, p, (gsize)(end - p + 1));
            p = end + 1;
            continue;
        }

        spec = find_tag_spec(tag.name);

        if (tag.closing) {
            if (spec != NULL && gsword_html_stack_contains(stack, tag.name))
                close_stack_until(out, stack, tag.name);
        } else if (spec != NULL && spec->skip_content) {
            p = gsword_html_skip_element_content(end + 1, tag.name);
            gsword_html_tag_clear(&tag);
            continue;
        } else if (spec != NULL) {
            if (spec->void_tag) {
                g_string_append_c(out, '<');
                g_string_append(out, tag.name);
                append_attrs(out, tag.name, tag.attrs);
                g_string_append_c(out, '>');
            } else if (!tag.self_closing) {
                g_string_append_c(out, '<');
                g_string_append(out, tag.name);
                append_attrs(out, tag.name, tag.attrs);
                g_string_append_c(out, '>');
                g_ptr_array_add(stack, g_strdup(tag.name));
            }
        }

        gsword_html_tag_clear(&tag);
        p = end + 1;
    }

    while (stack->len > 0) {
        gchar *top = g_ptr_array_steal_index(stack, stack->len - 1);

        g_string_append(out, "</");
        g_string_append(out, top);
        g_string_append_c(out, '>');
        g_free(top);
    }

    g_ptr_array_unref(stack);
    return g_string_free(out, FALSE);
}

static gboolean
looks_like_block(const gchar *name)
{
    const TagSpec *spec = find_tag_spec(name);

    return spec != NULL && spec->block;
}

static gchar *
html_to_text_internal(const gchar *html)
{
    GString *out;
    const gchar *p;
    gchar last = '\0';

    if (html == NULL)
        return g_strdup("");

    out = g_string_new(NULL);
    p = html;

    while (*p != '\0') {
        if (*p == '<') {
            const gchar *end;
            GswordHtmlTag tag;

            if (g_str_has_prefix(p, "<!--")) {
                const gchar *comment_end = g_strstr_len(p + 4, -1, "-->");

                p = comment_end != NULL ? comment_end + 3 : p + strlen(p);
                continue;
            }
            if (g_str_has_prefix(p, "<!") || g_str_has_prefix(p, "<?")) {
                const gchar *decl_end = strchr(p, '>');

                p = decl_end != NULL ? decl_end + 1 : p + strlen(p);
                continue;
            }

            end = gsword_html_find_tag_end(p + 1);
            if (end == NULL) {
                g_string_append(out, p);
                break;
            }
            if (!gsword_html_parse_tag(p + 1, end, &tag)) {
                p = end + 1;
                continue;
            }

            if (!tag.closing && tag.name != NULL) {
                const TagSpec *spec = find_tag_spec(tag.name);

                if (spec != NULL && spec->skip_content) {
                    p = gsword_html_skip_element_content(end + 1, tag.name);
                    gsword_html_tag_clear(&tag);
                    continue;
                }
            }

            if (tag.name != NULL) {
                if (g_strcmp0(tag.name, "br") == 0 ||
                    (looks_like_block(tag.name) && last != '\n')) {
                    g_string_append_c(out, '\n');
                    last = '\n';
                }
            }

            gsword_html_tag_clear(&tag);
            p = end + 1;
            continue;
        }

        if (*p == '&') {
            gchar *replacement = NULL;
            gsize consumed = 0;

            if (gsword_html_decode_entity_at(p, &replacement, &consumed)) {
                g_string_append(out, replacement);
                last = replacement[strlen(replacement) - 1];
                g_free(replacement);
                p += consumed;
                continue;
            }
            g_string_append_c(out, '&');
            last = '&';
            p++;
            continue;
        }

        g_string_append_c(out, *p);
        last = *p;
        p++;
    }

    while (out->len > 0 &&
           (out->str[out->len - 1] == '\n' || out->str[out->len - 1] == ' '))
        g_string_truncate(out, out->len - 1);

    return g_string_free(out, FALSE);
}

gchar *
gsword_html_to_text(const gchar *html)
{
    return html_to_text_internal(html);
}
