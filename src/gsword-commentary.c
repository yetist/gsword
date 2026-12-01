/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-commentary.c: turn OSIS commentary milestones into linked sections
 *
 * This file is part of gsword.
 */

#include "gsword-commentary.h"
#include "gsword-html-parser.h"

#include <string.h>



static gchar *
tag_name(const gchar *start, const gchar *end)
{
    GswordHtmlTag tag;
    gchar *name = NULL;

    if (gsword_html_parse_tag(start, end, &tag)) {
        name = g_strdup(tag.name);
        gsword_html_tag_clear(&tag);
    }
    return name;
}


static gboolean
is_reference_safe(const gchar *reference)
{
    if (reference == NULL || *reference == '\0')
        return FALSE;
    if (strlen(reference) > 256)
        return FALSE;
    for (const gchar *p = reference; *p != '\0'; p++) {
        if (!g_ascii_isalnum(*p) && *p != '.' && *p != ':' && *p != '-')
            return FALSE;
    }
    return TRUE;
}

static gchar *
format_reference_part(const gchar *part)
{
    gchar **fields;
    guint count;
    gchar *result;

    fields = g_strsplit(part, ".", -1);
    count = g_strv_length(fields);
    if (count >= 3) {
        gchar **book_fields = g_new0(gchar *, count - 1);
        gchar *book_only;
        gchar *chapter;
        gchar *verse;

        for (guint i = 0; i + 2 < count; i++)
            book_fields[i] = fields[i];
        book_only = g_strjoinv(" ", book_fields);
        chapter = g_strdup(fields[count - 2]);
        verse = g_strdup(fields[count - 1]);
        result = g_strdup_printf("%s %s:%s", book_only, chapter, verse);
        g_free(verse);
        g_free(chapter);
        g_free(book_only);
        g_free(book_fields);
    } else if (count == 2) {
        result = g_strdup_printf("%s:%s", fields[0], fields[1]);
    } else {
        result = g_strdup(part);
    }
    g_strfreev(fields);
    return result;
}

static gchar *
format_reference(const gchar *reference)
{
    const gchar *dash = strchr(reference, '-');

    if (dash != NULL) {
        gchar *start = g_strndup(reference, (gsize)(dash - reference));
        gchar *end = g_strdup(dash + 1);
        gchar *formatted_start = format_reference_part(start);
        gchar *formatted_end = format_reference_part(end);
        gchar *result = g_strdup_printf("%s – %s", formatted_start,
                                        formatted_end);

        g_free(formatted_end);
        g_free(formatted_start);
        g_free(end);
        g_free(start);
        return result;
    }
    return format_reference_part(reference);
}

static gchar *
section_id(const gchar *sid)
{
    GString *id = g_string_new("c-");

    if (sid != NULL) {
        for (const gchar *p = sid; *p != '\0'; p++) {
            if (g_ascii_isalnum(*p) || *p == '-' || *p == '_' || *p == ':')
                g_string_append_c(id, *p);
            else
                g_string_append_c(id, '_');
        }
    }
    if (id->len == 2)
        g_string_append(id, "section");
    return g_string_free(id, FALSE);
}

static void
append_section_start(GString *out, const gchar *sid, const gchar *reference,
                     gboolean open)
{
    gchar *id = section_id(sid);

    g_string_append_printf(out,
                           "<details class=\"commentary-section\" id=\"%s\"%s>",
                           id, open ? " open" : "");
    g_free(id);
    g_string_append(out, "<summary>");
    if (is_reference_safe(reference)) {
        gchar *label = format_reference(reference);
        gchar *escaped_label = g_markup_escape_text(label, -1);
        gchar *escaped_ref = g_uri_escape_string(reference, NULL, FALSE);

        g_string_append_printf(
            out,
            "<a class=\"commentary-ref\" href=\"gsword://verse/%s\" "
            "title=\"%s\">%s</a>",
            escaped_ref, escaped_label, escaped_label);
        g_free(escaped_ref);
        g_free(escaped_label);
        g_free(label);
    }
    g_string_append(out, "</summary>");
}

gchar *
gsword_commentary_format_html(const gchar *html)
{
    GString *out;
    const gchar *p;
    gint open_sections = 0;
    gint section_index = 0;

    if (html == NULL)
        return g_strdup("");

    out = g_string_new(NULL);
    p = html;
    while (*p != '\0') {
        if (*p != '<') {
            const gchar *lt = strchr(p, '<');
            gsize length = lt != NULL ? (gsize)(lt - p) : strlen(p);

            g_string_append_len(out, p, (gssize)length);
            p += length;
            continue;
        }

        if (g_str_has_prefix(p, "<!--")) {
            const gchar *end = g_strstr_len(p + 4, -1, "-->");

            p = end != NULL ? end + 3 : p + strlen(p);
            continue;
        }
        if (g_str_has_prefix(p, "<!") || g_str_has_prefix(p, "<?")) {
            const gchar *end = strchr(p, '>');

            p = end != NULL ? end + 1 : p + strlen(p);
            continue;
        }

        {
            const gchar *end = gsword_html_find_tag_end(p + 1);
            gchar *name;
            gchar *attrs_start;
            gchar *sid;
            gchar *eid;
            gchar *type;
            gchar *reference;
            gboolean self_closing;

            if (end == NULL) {
                g_string_append(out, p);
                break;
            }
            name = tag_name(p + 1, end);
            if (name == NULL) {
                g_string_append_len(out, p, (gssize)(end - p + 1));
                p = end + 1;
                continue;
            }

            attrs_start = g_strndup(p + 1 + strlen(name),
                                    (gsize)(end - (p + 1 + strlen(name))));
            sid = gsword_html_find_attr(attrs_start, "sid");
            eid = gsword_html_find_attr(attrs_start, "eid");
            type = gsword_html_find_attr(attrs_start, "type");
            reference = gsword_html_find_attr(attrs_start, "annotateref");
            self_closing = end > p && end[-1] == '/';

            if (g_strcmp0(name, "div") == 0 &&
                (sid != NULL || eid != NULL)) {
                gboolean is_section =
                    (type != NULL && g_ascii_strcasecmp(type, "section") == 0) ||
                    (type == NULL && reference != NULL);

                if (is_section) {
                    if (eid != NULL && sid == NULL) {
                        if (open_sections > 0) {
                            g_string_append(out, "</details>");
                            open_sections--;
                        }
                    } else if (sid != NULL) {
                        append_section_start(out, sid, reference,
                                             section_index == 0);
                        section_index++;
                        open_sections++;
                    }
                }
                /* Paragraph and other milestone-only divs are structural
                 * markers, not renderable blocks. */
                g_free(reference);
                g_free(type);
                g_free(eid);
                g_free(sid);
                g_free(attrs_start);
                g_free(name);
                p = end + 1;
                continue;
            }

            g_string_append_len(out, p, (gssize)(end - p + 1));
            p = end + 1;
            g_free(reference);
            g_free(type);
            g_free(eid);
            g_free(sid);
            g_free(attrs_start);
            g_free(name);
            (void)self_closing;
        }
    }

    while (open_sections > 0) {
        g_string_append(out, "</details>");
        open_sections--;
    }

    return g_string_free(out, FALSE);
}
