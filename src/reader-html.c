/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-html.c: build chapter HTML for the scripture reader
 */

#include "reader-html.h"
#include "gsword-html-document.h"
#include "gsword-html-sanitizer.h"
#include "gsword-crossref.h"
#include "gsword-html-parser.h"

#include <glib/gi18n.h>
#include <string.h>

static const gchar reader_css[] =
    "html, body { background-color: #ffffff !important;"
    " color: #1d1d1d !important; }\n"
    "html { font-size: calc(16px * var(--gsword-font-scale, 1)); }\n"
    ".gsword-chapter { counter-reset: gsword-verse; }\n"
    ".gsword-chapter-title { margin: 0 0 1.2rem; font-size: 1.15rem; }\n"
    "body { max-width: var(--gsword-reading-width, 54rem); }\n"
    ".gsword-verse {\n"
    "  margin: 0 0 var(--gsword-paragraph-spacing, 0.85rem);\n"
    "  padding: 0.12rem 0.2rem;\n"
    "  border-radius: 0.3rem;\n"
    "}\n"
    ".gsword-verse-number {\n"
    "  font-size: 0.72em;\n"
    "  font-weight: 600;\n"
    "  opacity: 0.62;\n"
    "  text-decoration: none;\n"
    "  margin-inline-end: 0.35em;\n"
    "}\n"
    ".gsword-verse.gsword-active { background: #dbeafe; }\n"
    ".gsword-verse.gsword-range { background: #ede9fe; }\n"
    ".gsword-verse.gsword-highlight { background: #fff0a8; }\n"
    ".gsw-heading { margin: 1.1rem 0 0.35rem; font-weight: 600;"
    " color: #374151; }\n"
    ".gsw-heading:first-child { margin-top: 0.2rem; }\n"
    ".gsw-strongs { font-size: 0.72em; vertical-align: super;"
    " text-decoration: none; opacity: 0.78; margin-inline-start: 0.08em; }\n"
    ".gsw-strongs:hover { opacity: 1; text-decoration: underline; }\n"
    ".gsword-commentary-marker { font-size: 0.72em; opacity: 0.62;"
    " text-decoration: none; margin-inline-end: 0.2em; }\n"
    ".gsword-crossref-inline { color: #1a5fb4;"
    " text-decoration: underline dotted; text-underline-offset: 2px;"
    " cursor: pointer; }\n"
    ".gsword-crossref-inline:hover { background: rgba(26,95,180,0.08);"
    " text-decoration: underline solid; }\n"
    ".gsword-crossref-marker { font-size: 0.72em; vertical-align: super;"
    " text-decoration: none; opacity: 0.55; margin-inline-start: 0.12em; }\n"
    ".gsword-crossref-marker:hover { opacity: 1; text-decoration: underline; }\n"
    ".gsword-commentary-marker:hover { opacity: 1; }\n"
    ".gsword-verse.has-commentary .gsword-verse-number { opacity: 0.9; }\n";

static gchar *
preview_from_text(const gchar *text)
{
    gchar *line;
    const gchar *newline;
    gchar *preview;

    if (text == NULL || *text == '\0')
        return NULL;
    newline = strchr(text, '\n');
    line = newline != NULL ? g_strndup(text, (gsize)(newline - text))
                           : g_strdup(text);
    g_strstrip(line);
    if (*line == '\0') {
        g_free(line);
        return NULL;
    }
    if (g_utf8_strlen(line, -1) > 120)
        preview = g_utf8_substring(line, 0, 120);
    else
        preview = g_strdup(line);
    g_free(line);
    return preview;
}

static gboolean
commentary_has_entry(GswModule *commentary, const gchar *osis,
                     gchar **preview_out)
{
    GError *error = NULL;
    gchar *saved;
    gchar *text = NULL;
    gchar *rendered = NULL;
    gboolean has_entry = FALSE;

    if (preview_out != NULL)
        *preview_out = NULL;
    if (commentary == NULL || osis == NULL || *osis == '\0')
        return FALSE;
    saved = g_strdup(gsw_module_get_key_text(commentary));
    if (gsw_module_set_key_text(commentary, osis, &error)) {
        text = gsw_module_get_text(commentary, &error);
        if (text != NULL && *text != '\0') {
            has_entry = TRUE;
        } else {
            g_clear_pointer(&text, g_free);
            g_clear_error(&error);
            rendered = gsw_module_get_render_html(commentary, &error);
            has_entry = rendered != NULL && *rendered != '\0';
            if (has_entry && preview_out != NULL) {
                gchar *plain = gsword_html_to_text(rendered);

                *preview_out = preview_from_text(plain);
                g_free(plain);
            }
        }
    }
    if (has_entry && preview_out != NULL && *preview_out == NULL)
        *preview_out = preview_from_text(text);
    g_free(rendered);
    g_free(text);
    g_clear_error(&error);
    if (saved != NULL && *saved != '\0')
        gsw_module_set_key_text(commentary, saved, NULL);
    g_free(saved);
    return has_entry;
}

static gboolean
is_empty_div_tag(const gchar *p)
{
    const gchar *end;

    if (!g_str_has_prefix(p, "<div "))
        return FALSE;
    end = strchr(p, '>');
    return end != NULL && end > p && end[-1] == '/';
}

static gchar *
extract_leading_headings(const gchar *html, gchar **rest)
{
    static const gchar tag[] = "<div class=\"gsw-heading\">";
    GString *headings = g_string_new(NULL);
    const gchar *p = html != NULL ? html : "";
    const gchar *scan = p;

    while (TRUE) {
        const gchar *start;
        const gchar *end;

        while (g_ascii_isspace(*scan))
            scan++;
        if (is_empty_div_tag(scan)) {
            scan = strchr(scan, '>') + 1;
            continue;
        }
        if (!g_str_has_prefix(scan, tag))
            break;
        start = scan;
        end = strstr(scan + strlen(tag), "</div>");
        if (end == NULL)
            break;
        end += strlen("</div>");
        g_string_append_len(headings, start, (gssize)(end - start));
        g_string_append_c(headings, '\n');
        scan = end;
    }
    if (headings->len == 0) {
        g_string_free(headings, TRUE);
        *rest = g_strdup(html != NULL ? html : "");
        return NULL;
    }
    *rest = g_strdup(scan);
    return g_string_free(headings, FALSE);
}

static gchar *
wrap_crossref_text(const gchar *html, const gchar *display, gint verse)
{
    GString *out;
    const gchar *p;
    gint anchor_depth = 0;
    gboolean wrapped = FALSE;

    if (html == NULL || display == NULL || *display == '\0')
        return NULL;
    out = g_string_new(NULL);
    p = html;
    while (*p != '\0') {
        if (*p == '<') {
            const gchar *end = gsword_html_find_tag_end(p + 1);
            gsize len;

            if (end == NULL) {
                g_string_append(out, p);
                break;
            }
            len = (gsize)(end - p + 1);
            if (g_str_has_prefix(p, "<a") &&
                (p[2] == ' ' || p[2] == '>'))
                anchor_depth++;
            else if (g_str_has_prefix(p, "</a") &&
                     (p[3] == '>' || g_ascii_isspace(p[3])))
                anchor_depth--;
            if (anchor_depth < 0)
                anchor_depth = 0;
            g_string_append_len(out, p, (gssize)len);
            p = end + 1;
            continue;
        }
        {
            const gchar *next = strchr(p, '<');
            const gchar *match = (!wrapped && anchor_depth == 0)
                               ? strstr(p, display) : NULL;

            if (match != NULL && (next == NULL || match < next)) {
                gchar *escaped = g_markup_escape_text(display, -1);

                g_string_append_len(out, p, (gssize)(match - p));
                g_string_append_printf(
                    out,
                    "<a class=\"gsword-crossref-inline\" "
                    "href=\"gsword://crossref/%d\">",
                    verse);
                g_string_append(out, escaped);
                g_string_append(out, "</a>");
                g_free(escaped);
                p = match + strlen(display);
                wrapped = TRUE;
                continue;
            }
            if (next == NULL) {
                g_string_append(out, p);
                break;
            }
            g_string_append_len(out, p, (gssize)(next - p));
            p = next;
        }
    }
    if (!wrapped) {
        g_string_free(out, TRUE);
        return NULL;
    }
    return g_string_free(out, FALSE);
}

static gchar *
make_crossref_marker(gint verse)
{
    gchar *title = g_markup_escape_text(_("Cross-references"), -1);
    gchar *marker = g_strdup_printf(
        "<a class=\"gsword-crossref-marker\" "
        "href=\"gsword://crossref/%d\" title=\"%s\">⊕</a> ",
        verse, title);

    g_free(title);
    return marker;
}

static gchar *
build_fragment(GswModule *module, GswModule *commentary,
               gboolean show_strongs, gboolean show_headings,
               gchar **title, gchar **language)
{
    GswVerseKey *key;
    GswModuleInfo *info;
    gchar *original;
    gchar *book_name;
    gchar *book_escaped;
    gint book;
    gint chapter;
    gint maximum;
    gint verse;
    GString *body;
    gboolean has_verse = FALSE;
    const gchar *strongs_option;
    const gchar *headings_option;
    gchar *saved_strongs;
    gchar *saved_headings;

    if (module == NULL ||
        gsw_key_get_kind(gsw_module_get_key(module)) != GSW_KEY_KIND_VERSE)
        return NULL;

    key = (GswVerseKey *)gsw_module_get_key(module);
    book = gsw_verse_key_get_book(key);
    chapter = gsw_verse_key_get_chapter(key);
    maximum = gsw_verse_key_get_verse_max(key);
    if (book < 1 || chapter < 1 || maximum < 1)
        return NULL;

    book_name = g_strdup(gsw_verse_key_get_book_name(key));
    book_escaped = g_markup_escape_text(book_name, -1);
    original = g_strdup(gsw_module_get_key_text(module));
    strongs_option = gsw_module_get_option(module, "Strong's Numbers");
    saved_strongs = g_strdup(strongs_option);
    if (strongs_option != NULL)
        gsw_module_set_option(module, "Strong's Numbers",
                              show_strongs ? "On" : "Off");
    headings_option = gsw_module_get_option(module, "Headings");
    saved_headings = g_strdup(headings_option);
    if (headings_option != NULL)
        gsw_module_set_option(module, "Headings", "On");
    body = g_string_new(NULL);

    g_string_append_printf(body,
                           "<div class=\"gsword-chapter\">\n"
                           "<h2 class=\"gsword-chapter-title\">%s %d</h2>\n",
                           book_escaped, chapter);

    for (verse = 1; verse <= maximum; verse++) {
        GError *error = NULL;
        gchar *html;
        gchar *osis;
        gchar *uri;
        gchar *crossref_marker = NULL;

        gsw_verse_key_set_verse(key, verse);
        if (!gsw_module_set_key_text(module, gsw_module_get_key_text(module),
                                     &error)) {
            g_clear_error(&error);
            break;
        }
        html = gsw_module_get_render_html(module, &error);
        if (html == NULL || *html == '\0') {
            g_free(html);
            g_clear_error(&error);
            break;
        }

        osis = gsw_verse_key_get_osis_ref(key);
        uri = osis != NULL ? g_uri_escape_string(osis, NULL, FALSE)
                           : g_strdup("");
        {
            gchar *commentary_preview = NULL;
            gboolean has_commentary = commentary != NULL &&
                                      commentary != module &&
                                      commentary_has_entry(commentary, osis,
                                                           &commentary_preview);
            gchar *marker = NULL;

            if (has_commentary && uri != NULL && *uri != '\0') {
                const gchar *commentary_name = gsw_module_get_name(commentary);

                if (commentary_name != NULL && *commentary_name != '\0') {
                    gchar *module_uri = g_uri_escape_string(
                        commentary_name, NULL, FALSE);
                    gchar *title_raw = commentary_preview != NULL
                        ? g_strdup_printf("%s: %s", _("Commentary"),
                                          commentary_preview)
                        : g_strdup(_("Open commentary"));
                    gchar *title_text = g_markup_escape_text(title_raw, -1);

                    marker = g_strdup_printf(
                        "<a class=\"gsword-commentary-marker\" "
                        "href=\"gsword://commentary/%s/%s\" "
                        "title=\"%s\">✎</a> ",
                        module_uri, uri, title_text);
                    g_free(title_text);
                    g_free(title_raw);
                    g_free(module_uri);
                }
            }
            g_free(commentary_preview);
            {
                gchar *verse_html = NULL;
                gchar *headings = extract_leading_headings(html, &verse_html);

                {
                    GPtrArray *crossrefs = gsword_crossref_collect(module,
                                                                   NULL);
                    gboolean all_wrapped = TRUE;

                    if (crossrefs != NULL && crossrefs->len > 0) {
                        for (guint i = 0; i < crossrefs->len; i++) {
                            GswordCrossref *item = g_ptr_array_index(
                                crossrefs, i);
                            gchar *wrapped = wrap_crossref_text(
                                verse_html, item->display, verse);

                            if (wrapped != NULL) {
                                g_free(verse_html);
                                verse_html = wrapped;
                            } else if (headings != NULL && show_headings) {
                                wrapped = wrap_crossref_text(
                                    headings, item->display, verse);
                                if (wrapped != NULL) {
                                    g_free(headings);
                                    headings = wrapped;
                                } else {
                                    all_wrapped = FALSE;
                                }
                            } else {
                                all_wrapped = FALSE;
                            }
                        }
                        if (!all_wrapped)
                            crossref_marker = make_crossref_marker(verse);
                    }
                    g_clear_pointer(&crossrefs, g_ptr_array_unref);
                }
                if (headings != NULL && show_headings)
                    g_string_append(body, headings);
                g_string_append_printf(
                    body,
                    "<div class=\"gsword-verse%s\" id=\"v%d\">"
                    "<a class=\"gsword-verse-number\" "
                    "href=\"gsword://verse/%s\">%d</a> %s%s%s</div>\n",
                    has_commentary ? " has-commentary" : "", verse, uri,
                    verse, crossref_marker != NULL ? crossref_marker : "",
                    marker != NULL ? marker : "", verse_html);
                g_free(headings);
                g_free(verse_html);
            }
            g_free(marker);
            g_free(crossref_marker);
        }
        g_free(uri);
        g_free(osis);
        g_free(html);
        g_clear_error(&error);
        has_verse = TRUE;
    }

    if (original != NULL) {
        gsw_module_set_key_text(module, original, NULL);
        g_free(original);
    }
    if (saved_strongs != NULL) {
        gsw_module_set_option(module, "Strong's Numbers", saved_strongs);
        g_free(saved_strongs);
    } else if (strongs_option != NULL) {
        gsw_module_set_option(module, "Strong's Numbers", "Off");
    }
    if (saved_headings != NULL) {
        gsw_module_set_option(module, "Headings", saved_headings);
        g_free(saved_headings);
    } else if (headings_option != NULL) {
        gsw_module_set_option(module, "Headings", "Off");
    }
    g_string_append(body, "</div>\n");

    if (!has_verse) {
        g_string_free(body, TRUE);
        g_free(book_escaped);
        g_free(book_name);
        return NULL;
    }

    if (title != NULL)
        *title = g_strdup_printf("%s %d", book_name, chapter);
    if (language != NULL) {
        info = gsw_module_get_info(module);
        *language = g_strdup(info != NULL ? gsw_module_info_get_language(info)
                                          : "en");
    }

    g_free(book_escaped);
    g_free(book_name);
    {
        gchar *sanitized = gsword_html_sanitize(body->str);

        g_string_free(body, TRUE);
        return sanitized;
    }
}

gchar *
gsword_reader_html_fragment(GswModule *module, gchar **title, gchar **language)
{
    return build_fragment(module, NULL, TRUE, TRUE, title, language);
}

gchar *
gsword_reader_html_document(GswModule *module)
{
    return gsword_reader_html_document_with_options(module, NULL, TRUE, TRUE);
}

gchar *
gsword_reader_html_document_with_options(GswModule *module,
                                         GswModule *commentary,
                                         gboolean show_strongs,
                                         gboolean show_headings)
{
    gchar *title = NULL;
    gchar *language = NULL;
    gchar *fragment;
    gchar *css;
    gchar *document;
    const gchar *name;

    fragment = build_fragment(module, commentary, show_strongs, show_headings,
                              &title, &language);
    if (fragment == NULL)
        return NULL;

    name = gsw_module_get_name(module);
    css = g_strdup_printf("%s\n%s",
                          gsword_html_document_default_css(), reader_css);
    document = gsword_html_document_build(title, language, fragment,
                                          NULL, name, css);
    g_free(css);
    g_free(fragment);
    g_free(language);
    g_free(title);
    return document;
}
