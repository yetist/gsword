/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-markup.c: convert simple module HTML to Pango markup
 */

#include "gsword-html-markup.h"
#include "gsword-html-parser.h"

#include <string.h>

typedef struct {
    const gchar *name;
    gboolean block;
    gboolean void_tag;
    gboolean skip_content;
    gboolean unsupported;
} MarkupTag;

static const MarkupTag markup_tags[] = {
    { "a", FALSE, FALSE, FALSE, FALSE },
    { "b", FALSE, FALSE, FALSE, FALSE },
    { "big", FALSE, FALSE, FALSE, FALSE },
    { "blockquote", TRUE, FALSE, FALSE, FALSE },
    { "br", FALSE, TRUE, FALSE, FALSE },
    { "caption", FALSE, FALSE, FALSE, FALSE },
    { "cite", FALSE, FALSE, FALSE, FALSE },
    { "code", FALSE, FALSE, FALSE, FALSE },
    { "dd", TRUE, FALSE, FALSE, FALSE },
    { "del", FALSE, FALSE, FALSE, FALSE },
    { "div", TRUE, FALSE, FALSE, FALSE },
    { "dl", TRUE, FALSE, FALSE, FALSE },
    { "dt", TRUE, FALSE, FALSE, FALSE },
    { "em", FALSE, FALSE, FALSE, FALSE },
    { "h1", TRUE, FALSE, FALSE, FALSE },
    { "h2", TRUE, FALSE, FALSE, FALSE },
    { "h3", TRUE, FALSE, FALSE, FALSE },
    { "h4", TRUE, FALSE, FALSE, FALSE },
    { "h5", TRUE, FALSE, FALSE, FALSE },
    { "h6", TRUE, FALSE, FALSE, FALSE },
    { "i", FALSE, FALSE, FALSE, FALSE },
    { "img", FALSE, TRUE, FALSE, TRUE },
    { "li", TRUE, FALSE, FALSE, FALSE },
    { "ol", TRUE, FALSE, FALSE, FALSE },
    { "p", TRUE, FALSE, FALSE, FALSE },
    { "pre", TRUE, FALSE, FALSE, FALSE },
    { "q", FALSE, FALSE, FALSE, FALSE },
    { "s", FALSE, FALSE, FALSE, FALSE },
    { "small", FALSE, FALSE, FALSE, FALSE },
    { "span", FALSE, FALSE, FALSE, FALSE },
    { "strike", FALSE, FALSE, FALSE, FALSE },
    { "strong", FALSE, FALSE, FALSE, FALSE },
    { "sub", FALSE, FALSE, FALSE, FALSE },
    { "sup", FALSE, FALSE, FALSE, FALSE },
    { "table", TRUE, FALSE, FALSE, TRUE },
    { "tbody", TRUE, FALSE, FALSE, TRUE },
    { "td", FALSE, FALSE, FALSE, TRUE },
    { "tfoot", TRUE, FALSE, FALSE, TRUE },
    { "th", FALSE, FALSE, FALSE, TRUE },
    { "thead", TRUE, FALSE, FALSE, TRUE },
    { "tr", TRUE, FALSE, FALSE, TRUE },
    { "tt", FALSE, FALSE, FALSE, FALSE },
    { "u", FALSE, FALSE, FALSE, FALSE },
    { "ul", TRUE, FALSE, FALSE, FALSE },

    { "applet", FALSE, FALSE, TRUE, TRUE },
    { "embed", FALSE, FALSE, TRUE, TRUE },
    { "iframe", FALSE, FALSE, TRUE, TRUE },
    { "math", FALSE, FALSE, TRUE, TRUE },
    { "noscript", FALSE, FALSE, TRUE, TRUE },
    { "object", FALSE, FALSE, TRUE, TRUE },
    { "script", FALSE, FALSE, TRUE, TRUE },
    { "style", FALSE, FALSE, TRUE, TRUE },
    { "svg", FALSE, FALSE, TRUE, TRUE },
    { "template", FALSE, FALSE, TRUE, TRUE },
};

static const MarkupTag *
find_markup_tag(const gchar *name)
{
    for (guint i = 0; i < G_N_ELEMENTS(markup_tags); i++) {
        if (g_strcmp0(markup_tags[i].name, name) == 0)
            return &markup_tags[i];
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
append_text(GString *out, const gchar *text, gsize length)
{
    gchar *raw;
    gchar *decoded;
    gchar *escaped;

    raw = g_strndup(text, length);
    decoded = decode_entities(raw);
    escaped = g_markup_escape_text(decoded, -1);
    g_string_append(out, escaped);
    g_free(escaped);
    g_free(decoded);
    g_free(raw);
}

static gboolean
markup_url_allowed(const gchar *url)
{
    gchar *lower;
    gboolean allowed;

    if (url == NULL || *url == '\0')
        return FALSE;

    lower = g_ascii_strdown(url, -1);
    for (const gchar *p = lower; *p != '\0'; p++) {
        if (g_ascii_iscntrl(*p) || *p == '\\') {
            g_free(lower);
            return FALSE;
        }
    }
    allowed = g_str_has_prefix(lower, "http://") ||
              g_str_has_prefix(lower, "https://") ||
              g_str_has_prefix(lower, "mailto:") ||
              g_str_has_prefix(lower, "gsword://");
    g_free(lower);
    return allowed;
}


static void
append_breaks(GString *out, guint count)
{
    guint existing = 0;

    for (gsize i = out->len; i > 0 && out->str[i - 1] == '\n'; i--)
        existing++;
    while (existing < count) {
        g_string_append_c(out, '\n');
        existing++;
    }
}

static const gchar *
inline_open_tag(const gchar *name)
{
    if (g_strcmp0(name, "b") == 0 || g_strcmp0(name, "strong") == 0)
        return "<b>";
    if (g_strcmp0(name, "i") == 0 || g_strcmp0(name, "em") == 0)
        return "<i>";
    if (g_strcmp0(name, "u") == 0)
        return "<u>";
    if (g_strcmp0(name, "s") == 0 || g_strcmp0(name, "strike") == 0 ||
        g_strcmp0(name, "del") == 0)
        return "<s>";
    if (g_strcmp0(name, "sub") == 0)
        return "<sub>";
    if (g_strcmp0(name, "sup") == 0)
        return "<sup>";
    if (g_strcmp0(name, "code") == 0 || g_strcmp0(name, "tt") == 0)
        return "<tt>";
    if (g_strcmp0(name, "small") == 0)
        return "<small>";
    if (g_strcmp0(name, "big") == 0)
        return "<big>";
    if (g_strcmp0(name, "q") == 0 || g_strcmp0(name, "cite") == 0)
        return "<i>";
    return NULL;
}

static const gchar *
inline_close_tag(const gchar *name)
{
    if (g_strcmp0(name, "b") == 0 || g_strcmp0(name, "strong") == 0)
        return "</b>";
    if (g_strcmp0(name, "i") == 0 || g_strcmp0(name, "em") == 0)
        return "</i>";
    if (g_strcmp0(name, "u") == 0)
        return "</u>";
    if (g_strcmp0(name, "s") == 0 || g_strcmp0(name, "strike") == 0 ||
        g_strcmp0(name, "del") == 0)
        return "</s>";
    if (g_strcmp0(name, "sub") == 0)
        return "</sub>";
    if (g_strcmp0(name, "sup") == 0)
        return "</sup>";
    if (g_strcmp0(name, "code") == 0 || g_strcmp0(name, "tt") == 0)
        return "</tt>";
    if (g_strcmp0(name, "small") == 0)
        return "</small>";
    if (g_strcmp0(name, "big") == 0)
        return "</big>";
    if (g_strcmp0(name, "q") == 0 || g_strcmp0(name, "cite") == 0)
        return "</i>";
    return NULL;
}


static void
close_inline_until(GString *out, GPtrArray *stack, const gchar *name)
{
    while (stack->len > 0) {
        gchar *top = g_ptr_array_steal_index(stack, stack->len - 1);
        gboolean done = g_strcmp0(top, name) == 0;
        const gchar *close;

        if (g_strcmp0(top, "a") == 0)
            close = "</a>";
        else if (top[0] == 'h' && top[1] >= '1' && top[1] <= '6')
            close = "</span>";
        else
            close = inline_close_tag(top);

        if (close != NULL)
            g_string_append(out, close);
        g_free(top);
        if (done)
            break;
    }
}

static gchar *
replace_par_markers(const gchar *text)
{
    GString *out = g_string_new(NULL);
    const gchar *p = text != NULL ? text : "";

    while (*p != '\0') {
        if (g_str_has_prefix(p, "\\par") &&
            !g_ascii_islower(p[4])) {
            g_string_append(out, "\n\n");
            p += 4;
        } else {
            g_string_append_c(out, *p);
            p++;
        }
    }
    return g_string_free(out, FALSE);
}

gchar *
gsword_html_to_pango_markup(const gchar *html, gboolean *needs_web_fallback)
{
    GString *out;
    GPtrArray *stack;
    gchar *normalized;
    const gchar *p;

    if (needs_web_fallback != NULL)
        *needs_web_fallback = FALSE;
    if (html == NULL)
        return g_strdup("");

    normalized = replace_par_markers(html);
    out = g_string_new(NULL);
    stack = g_ptr_array_new_with_free_func(g_free);
    p = normalized;

    while (*p != '\0') {
        if (*p == '<') {
            const gchar *end;
            GswordHtmlTag tag;
            const MarkupTag *spec;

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
                append_text(out, p, strlen(p));
                break;
            }
            if (!gsword_html_parse_tag(p + 1, end, &tag)) {
                p = end + 1;
                continue;
            }
            spec = find_markup_tag(tag.name);
            if (spec != NULL && spec->unsupported && needs_web_fallback != NULL)
                *needs_web_fallback = TRUE;

            if (!tag.closing && spec != NULL && spec->skip_content &&
                !tag.self_closing) {
                p = gsword_html_skip_element_content(end + 1, tag.name);
                gsword_html_tag_clear(&tag);
                continue;
            }

            if (tag.closing && gsword_html_stack_contains(stack, tag.name)) {
                close_inline_until(out, stack, tag.name);
            } else if (!tag.closing && spec != NULL) {
                if (spec->void_tag) {
                    if (g_strcmp0(tag.name, "br") == 0) {
                        g_string_append_c(out, '\n');
                    } else if (g_strcmp0(tag.name, "img") == 0) {
                        gchar *raw = gsword_html_find_attr(tag.attrs, "alt");
                        gchar *alt = raw != NULL ? decode_entities(raw) : NULL;

                        g_free(raw);

                        if (alt != NULL && *alt != '\0') {
                            gchar *escaped = g_markup_escape_text(alt, -1);

                            g_string_append(out, "[");
                            g_string_append(out, escaped);
                            g_string_append_c(out, ']');
                            g_free(escaped);
                        }
                        g_free(alt);
                    }
                } else if (spec->block) {
                    append_breaks(out, 2);
                    if (g_strcmp0(tag.name, "li") == 0)
                        g_string_append(out, "• ");
                    if (tag.name[0] == 'h' && tag.name[1] >= '1' &&
                        tag.name[1] <= '6') {
                        g_string_append(out, tag.name[1] <= '2'
                                             ? "<span size=\"x-large\" "
                                               "weight=\"bold\">"
                                             : "<span size=\"large\" "
                                               "weight=\"bold\">");
                        g_ptr_array_add(stack, g_strdup(tag.name));
                    }
                } else if (g_strcmp0(tag.name, "a") == 0) {
                    gchar *raw = gsword_html_find_attr(tag.attrs, "href");
                    gchar *href = raw != NULL ? decode_entities(raw) : NULL;

                    g_free(raw);

                    if (href != NULL && markup_url_allowed(href) &&
                        !gsword_html_stack_contains(stack, "a")) {
                        gchar *escaped = g_markup_escape_text(href, -1);

                        g_string_append_printf(out, "<a href=\"%s\">",
                                               escaped);
                        g_free(escaped);
                        g_ptr_array_add(stack, g_strdup("a"));
                    }
                    g_free(href);
                } else {
                    const gchar *open = inline_open_tag(tag.name);

                    if (open != NULL) {
                        g_string_append(out, open);
                        g_ptr_array_add(stack, g_strdup(tag.name));
                    }
                }
            }

            if (tag.closing && spec != NULL && spec->block)
                append_breaks(out, 2);
            gsword_html_tag_clear(&tag);
            p = end + 1;
            continue;
        }

        {
            const gchar *lt = strchr(p, '<');
            gsize length = lt != NULL ? (gsize)(lt - p) : strlen(p);

            append_text(out, p, length);
            p += length;
        }
    }

    while (stack->len > 0) {
        gchar *top = g_ptr_array_steal_index(stack, stack->len - 1);
        const gchar *close;

        if (g_strcmp0(top, "a") == 0)
            close = "</a>";
        else if (top[0] == 'h' && top[1] >= '1' && top[1] <= '6')
            close = "</span>";
        else
            close = inline_close_tag(top);
        if (close != NULL)
            g_string_append(out, close);
        g_free(top);
    }

    g_ptr_array_unref(stack);
    g_free(normalized);

    while (out->len > 0 &&
           (out->str[out->len - 1] == '\n' || out->str[out->len - 1] == ' '))
        g_string_truncate(out, out->len - 1);

    return g_string_free(out, FALSE);
}
