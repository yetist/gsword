/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-html-document.c: build safe HTML documents for module content
 */

#include "gsword-html-document.h"
#include "gsword-html-sanitizer.h"

#include <string.h>

const gchar *
gsword_html_document_default_css(void)
{
    return
        ":root { color-scheme: light dark; }\n"
        "html, body { margin: 0; padding: 0; background-color: #ffffff;\n"
        "             color: #1d1d1d; }\n"
        "@media (prefers-color-scheme: dark) {\n"
        "  html, body { background-color: #1e1e1e; color: #eeeeec; }\n"
        "}\n"
        "body {\n"
        "  max-width: 54rem;\n"
        "  margin: 0 auto;\n"
        "  padding: 1.5rem 2rem 3rem;\n"
        "  font-family: system-ui, sans-serif;\n"
        "  font-size: 1rem;\n"
        "  line-height: 1.65;\n"
        "  overflow-wrap: break-word;\n"
        "}\n"
        ".gsword-document p { margin: 0 0 0.9em; }\n"
        ".gsword-document p, .gsword-document li, .gsword-document dt,"
        " .gsword-document dd, .gsword-document td, .gsword-document th"
        " { unicode-bidi: plaintext; }\n"
        ".gsword-document h1, .gsword-document h2, .gsword-document h3,\n"
        ".gsword-document h4, .gsword-document h5, .gsword-document h6 {\n"
        "  line-height: 1.3;\n"
        "  margin: 1.2em 0 0.4em;\n"
        "}\n"
        ".gsword-document ul, .gsword-document ol {\n"
        "  padding-inline-start: 1.5em;\n"
        "  margin: 0 0 0.9em;\n"
        "}\n"
        ".gsword-document blockquote {\n"
        "  margin: 0.8em 0;\n"
        "  padding-inline-start: 1em;\n"
        "  border-inline-start: 3px solid #8886;\n"
        "}\n"
        ".gsword-document img { max-width: 100%; height: auto; }\n"
        ".gsword-document table { border-collapse: collapse; max-width: 100%; }\n"
        ".gsword-document td, .gsword-document th {\n"
        "  border: 1px solid #8886;\n"
        "  padding: 0.2em 0.45em;\n"
        "}\n"
        ".gsword-document pre, .gsword-document pre.gsword-plain {\n"
        "  white-space: pre-wrap;\n"
        "  font-family: inherit;\n"
        "  margin: 0;\n"
        "}\n"
        ".gsword-heading { font-weight: 600; margin: 1rem 0 0.25rem; }\n"
        ".gsword-strongs, .gsword-morph {\n"
        "  font-size: 0.78em;\n"
        "  opacity: 0.65;\n"
        "  margin-inline-start: 0.15em;\n"
        "}\n"
        ".gsword-crossref { color: #3584e4; }\n"
        ".gsword-footnote { color: #777; font-size: 0.85em; }\n"
        ".gsword-words-of-christ { color: #c01c28; }\n"
        ".gsword-word { white-space: normal; }\n"
        ".commentary-section { margin: 0.7em 0; padding-inline-start: 0.65em;"
        " border-inline-start: 2px solid #3584e455; }\n"
        ".commentary-section.commentary-active { border-inline-start-color:"
        " #3584e4; background: #3584e40d; }\n"
        ".commentary-section > summary { cursor: pointer;"
        " margin: 0 0 0.35em; }\n"
        ".gsword-interlinear-wrap { overflow: auto; max-height: 55vh;"
        " margin-bottom: 0.6em; }\n"
        ".gsword-interlinear { width: 100%; min-width: 520px;"
        " table-layout: fixed; border-collapse: collapse;"
        " font-size: 0.88em; }\n"
        ".gsword-interlinear th { text-align: start; font-size: 0.82em;"
        " opacity: 0.7; border-bottom: 1px solid #8886; padding: 0.3em;"
        " position: sticky; top: 0; background: #ffffff; z-index: 1; }\n"
        "@media (prefers-color-scheme: dark) {"
        " .gsword-interlinear th { background: #1e1e1e; } }\n"
        ".gsword-interlinear td { border-bottom: 1px solid #8883;"
        " padding: 0.35em 0.4em; vertical-align: top; }\n"
        ".gsword-interlinear .il-word { font-size: 1.12em; }\n"
        ".gsword-interlinear .il-strong,"
        " .gsword-interlinear .il-morph { white-space: nowrap; }\n"
        ".gsword-interlinear tbody tr:hover {"
        " background: #3584e40d; }\n"
        ".gsword-interlinear .il-gloss,"
        " .gsword-interlinear .il-translation { font-size: 0.9em;"
        " opacity: 0.85; white-space: nowrap; overflow: hidden;"
        " text-overflow: ellipsis; }\n"
        ".gsword-interlinear-full { font-size: 0.9em; margin: 0.4em 0 0; }\n"
        ".gsword-interlinear-full > summary { cursor: pointer;"
        " opacity: 0.75; }\n"
        ".commentary-ref { display: inline-block; margin: 0 0 0.35em;"
        " padding: 0.05em 0.45em; border-radius: 0.35em;"
        " background: #3584e41a; color: #3584e4; font-size: 0.82em;"
        " font-weight: 600; text-decoration: none; }\n"
        ".commentary-ref:hover { background: #3584e433;"
        " text-decoration: underline; }\n";
}

gchar *
gsword_html_document_module_uri(const gchar *module_name)
{
    gchar *escaped;

    if (module_name == NULL)
        return NULL;

    escaped = g_uri_escape_string(module_name, NULL, FALSE);
    {
        gchar *uri = g_strdup_printf("gsword://module/%s/", escaped);

        g_free(escaped);
        return uri;
    }
}

static gchar *
rewrite_module_urls(const gchar *html, const gchar *base_uri)
{
    GRegex *regex;
    gchar *replacement;
    gchar *result;
    gchar *base;

    if (html == NULL || base_uri == NULL || *base_uri == '\0')
        return g_strdup(html != NULL ? html : "");

    base = g_strdup(base_uri);
    if (!g_str_has_suffix(base, "/")) {
        gchar *with_slash = g_strconcat(base, "/", NULL);

        g_free(base);
        base = with_slash;
    }

    regex = g_regex_new("(src|href)=([\"'])/(?!/)", G_REGEX_CASELESS, 0, NULL);
    replacement = g_strdup_printf("\\1=\\2%s", base);
    result = g_regex_replace(regex, html, -1, 0, replacement, 0, NULL);

    g_free(replacement);
    g_regex_unref(regex);
    g_free(base);
    return result;
}

static gboolean
language_is_rtl(const gchar *language)
{
    static const gchar *const rtl_prefixes[] = {
        "ar", "ckb", "dv", "fa", "he", "ku", "ps", "ur", "yi", NULL
    };

    if (language == NULL)
        return FALSE;

    for (guint i = 0; rtl_prefixes[i] != NULL; i++) {
        gsize len = strlen(rtl_prefixes[i]);

        if (g_ascii_strncasecmp(language, rtl_prefixes[i], len) == 0 &&
            (language[len] == '\0' || language[len] == '-'))
            return TRUE;
    }
    return FALSE;
}

gchar *
gsword_html_document_build(const gchar *title,
                           const gchar *language,
                           const gchar *body_html,
                           const gchar *base_uri,
                           const gchar *module_name,
                           const gchar *css)
{
    gchar *sanitized;
    gchar *rewritten;
    gchar *effective_base = NULL;
    gchar *title_text;
    gchar *title_escaped;
    gchar *language_escaped;
    gchar *base_escaped = NULL;
    gchar *base_tag = NULL;
    gchar *document;
    const gchar *direction;

    sanitized = gsword_html_sanitize(body_html != NULL ? body_html : "");

    if (base_uri == NULL && module_name != NULL)
        effective_base = gsword_html_document_module_uri(module_name);
    else
        effective_base = g_strdup(base_uri);

    rewritten = rewrite_module_urls(sanitized, effective_base);

    title_text = (title != NULL && *title != '\0')
                 ? g_strdup(title)
                 : g_strdup("GSword");
    title_escaped = g_markup_escape_text(title_text, -1);
    language_escaped = g_markup_escape_text(
        language != NULL && *language != '\0' ? language : "en", -1);

    if (effective_base != NULL) {
        base_escaped = g_markup_escape_text(effective_base, -1);
        base_tag = g_strdup_printf("  <base href=\"%s\">\n", base_escaped);
    }

    direction = language_is_rtl(language) ? "rtl" : "ltr";

    document = g_strdup_printf(
        "<!doctype html>\n"
        "<html lang=\"%s\" dir=\"%s\">\n"
        "<head>\n"
        "  <meta charset=\"utf-8\">\n"
        "  <meta name=\"viewport\" content=\"width=device-width, "
        "initial-scale=1\">\n"
        "  <meta http-equiv=\"Content-Security-Policy\" content=\""
        "default-src 'none'; img-src gsword: data:; style-src "
        "gsword: 'unsafe-inline'; font-src gsword:; script-src 'none'; "
        "connect-src 'none'; media-src 'none'; object-src 'none'; "
        "frame-src 'none'; form-action 'none';\">\n"
        "%s"
        "  <title>%s</title>\n"
        "  <style>\n%s\n  </style>\n"
        "</head>\n"
        "<body class=\"gsword-document\">\n"
        "%s\n"
        "</body>\n"
        "</html>\n",
        language_escaped,
        direction,
        base_tag != NULL ? base_tag : "",
        title_escaped,
        css != NULL ? css : gsword_html_document_default_css(),
        rewritten);

    g_free(base_tag);
    g_free(base_escaped);
    g_free(language_escaped);
    g_free(title_escaped);
    g_free(title_text);
    g_free(rewritten);
    g_free(effective_base);
    g_free(sanitized);
    return document;
}

gchar *
gsword_html_document_build_module(const gchar *module_name,
                                  const gchar *title,
                                  const gchar *body_html)
{
    gchar *base;
    gchar *document;

    base = gsword_html_document_module_uri(module_name);
    document = gsword_html_document_build(title, NULL, body_html,
                                          base, module_name, NULL);
    g_free(base);
    return document;
}
