/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-html.c: sanitizer and HTML document tests
 */

#include "gsword-html-document.h"
#include "gsword-html-markup.h"
#include "gsword-html-sanitizer.h"

#include <glib.h>
#include <string.h>

static void
test_sanitize_script_and_frames(void)
{
    const gchar *input =
        "<p>hello</p>"
        "<script>alert(1)</script>"
        "<iframe src=\"https://example.com\">bad frame</iframe>"
        "<style>body { color: red; }</style>"
        "<p onclick=\"alert(2)\">ok</p>";
    gchar *output = gsword_html_sanitize(input);

    g_assert_nonnull(strstr(output, "hello"));
    g_assert_nonnull(strstr(output, "ok"));
    g_assert_null(strstr(output, "script"));
    g_assert_null(strstr(output, "alert"));
    g_assert_null(strstr(output, "iframe"));
    g_assert_null(strstr(output, "bad frame"));
    g_assert_null(strstr(output, "style"));
    g_assert_null(strstr(output, "onclick"));

    g_free(output);
}

static void
test_sanitize_attributes(void)
{
    const gchar *input =
        "<div class=\"gsw-heading\" style=\"color:red\" ID=\"verse-1\">"
        "<strong>Hi</strong><br/></div>";
    gchar *output = gsword_html_sanitize(input);

    g_assert_nonnull(strstr(output, "class=\"gsw-heading\""));
    g_assert_nonnull(strstr(output, "id=\"verse-1\""));
    g_assert_null(strstr(output, "style="));
    g_assert_nonnull(strstr(output, "<strong>Hi</strong>"));
    g_assert_nonnull(strstr(output, "<br>"));
    g_assert_nonnull(strstr(output, "</div>"));

    g_free(output);
}

static void
test_sanitize_details(void)
{
    gchar *output = gsword_html_sanitize(
        "<details open><summary>Title</summary>Body</details>");

    g_assert_nonnull(strstr(output, "<details"));
    g_assert_nonnull(strstr(output, " open"));
    g_assert_nonnull(strstr(output, "<summary>Title</summary>"));
    g_assert_nonnull(strstr(output, "Body"));
    g_assert_nonnull(strstr(output, "</details>"));

    g_free(output);
}

static void
test_sanitize_osis_tags(void)
{
    const gchar *input =
        "<div annotateRef=\"John.3.16\" annotateType=\"commentary\" "
        "type=\"section\"/>Text"
        "<div eID=\"gen2243\" type=\"paragraph\"/>";
    gchar *output = gsword_html_sanitize(input);

    g_assert_cmpstr(output, ==, "Text");

    g_free(output);
}

static void
test_sanitize_unclosed_tags(void)
{
    gchar *output = gsword_html_sanitize("<b>bold");

    g_assert_cmpstr(output, ==, "<b>bold</b>");

    g_free(output);
}

static void
test_url_policy(void)
{
    g_assert_false(gsword_html_url_is_allowed("javascript:alert(1)", FALSE));
    g_assert_false(gsword_html_url_is_allowed("JaVaScRiPt:alert(1)", FALSE));
    g_assert_false(gsword_html_url_is_allowed("vbscript:msgbox(1)", FALSE));
    g_assert_false(gsword_html_url_is_allowed("https://example.com/a", FALSE));
    g_assert_false(gsword_html_url_is_allowed("//example.com/a", FALSE));
    g_assert_false(gsword_html_url_is_allowed("data:text/html,<b>x</b>",
                                               FALSE));
    g_assert_false(gsword_html_url_is_allowed("data:image/png;base64,AAAA",
                                               FALSE));
    g_assert_false(gsword_html_url_is_allowed("file:///etc/passwd", FALSE));
    g_assert_false(gsword_html_url_is_allowed("java\nscript:alert(1)", FALSE));

    g_assert_true(gsword_html_url_is_allowed("/images/map.jpg", TRUE));
    g_assert_true(gsword_html_url_is_allowed("images/map.jpg", TRUE));
    g_assert_true(gsword_html_url_is_allowed("#verse-1", FALSE));
    g_assert_true(gsword_html_url_is_allowed(
        "gsword://module/KJV/images/map.jpg", TRUE));
    g_assert_true(gsword_html_url_is_allowed(
        "data:image/png;base64,AAAA", TRUE));
    g_assert_true(gsword_html_url_is_allowed(
        "data:image/jpeg;base64,AAAA", TRUE));
}

static void
test_to_text(void)
{
    const gchar *input =
        "<p>Hello &amp; <b>world</b></p><br>next<script>bad()</script>";
    gchar *text = gsword_html_to_text(input);

    g_assert_nonnull(strstr(text, "Hello & world"));
    g_assert_nonnull(strstr(text, "next"));
    g_assert_null(strchr(text, '<'));
    g_assert_null(strstr(text, "bad"));

    g_free(text);
}

static void
test_pango_markup(void)
{
    gboolean fallback = FALSE;
    gchar *markup;

    markup = gsword_html_to_pango_markup("One\\parTwo", &fallback);
    g_assert_false(fallback);
    g_assert_nonnull(strstr(markup, "One\n\nTwo"));
    g_free(markup);

    markup = gsword_html_to_pango_markup(
        "<p>Hello <b>world</b></p>"
        "<p><a href=\"https://example.com\">link</a></p>"
        "<h2>Title</h2>", &fallback);
    g_assert_false(fallback);
    g_assert_nonnull(strstr(markup, "Hello <b>world</b>"));
    g_assert_nonnull(strstr(markup,
        "<a href=\"https://example.com\">link</a>"));
    g_assert_nonnull(strstr(markup, "size=\"x-large\""));
    g_free(markup);

    markup = gsword_html_to_pango_markup("1 < 2 & 3", &fallback);
    g_assert_false(fallback);
    g_assert_nonnull(strstr(markup, "1 &lt; 2 &amp; 3"));
    g_free(markup);

    markup = gsword_html_to_pango_markup(
        "<script>bad()</script><table><tr><td>cell</td></tr></table>",
        &fallback);
    g_assert_true(fallback);
    g_assert_null(strstr(markup, "bad()"));
    g_assert_nonnull(strstr(markup, "cell"));
    g_free(markup);

    markup = gsword_html_to_pango_markup("<img src=\"x.png\">", &fallback);
    g_assert_true(fallback);
    g_free(markup);

    markup = gsword_html_to_pango_markup(
        "<img src=\"x.png\" alt=\"map\">", &fallback);
    g_assert_true(fallback);
    g_assert_nonnull(strstr(markup, "[map]"));
    g_free(markup);

    markup = gsword_html_to_pango_markup("C:\\parsley", &fallback);
    g_assert_false(fallback);
    g_assert_cmpstr(markup, ==, "C:\\parsley");
    g_free(markup);
}

static void
test_document_build(void)
{
    const gchar *fragment =
        "<p>Hello</p><script>bad()</script>"
        "<img src=\"/images/map.jpg\" alt=\"map\">";
    gchar *document = gsword_html_document_build(
        "A < B", "en", fragment, NULL, "Test Module", NULL);

    g_assert_nonnull(strstr(document, "<title>A &lt; B</title>"));
    g_assert_nonnull(strstr(document,
        "<base href=\"gsword://module/Test%20Module/\">"));
    g_assert_nonnull(strstr(document,
        "src=\"gsword://module/Test%20Module/images/map.jpg\""));
    g_assert_nonnull(strstr(document, "class=\"gsword-document\""));
    g_assert_nonnull(strstr(document, "Content-Security-Policy"));
    g_assert_null(strstr(document, "<script"));

    g_free(document);
}

static void
test_document_rtl(void)
{
    gchar *document = gsword_html_document_build(
        "Title", "he", "<p>שלום</p>", NULL, "Test", NULL);

    g_assert_nonnull(strstr(document, "lang=\"he\" dir=\"rtl\""));

    g_free(document);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/html/sanitize-script", test_sanitize_script_and_frames);
    g_test_add_func("/html/sanitize-attributes", test_sanitize_attributes);
    g_test_add_func("/html/sanitize-osis", test_sanitize_osis_tags);
    g_test_add_func("/html/sanitize-unclosed", test_sanitize_unclosed_tags);
    g_test_add_func("/html/sanitize-details", test_sanitize_details);
    g_test_add_func("/html/url-policy", test_url_policy);
    g_test_add_func("/html/to-text", test_to_text);
    g_test_add_func("/html/pango-markup", test_pango_markup);
    g_test_add_func("/html/document", test_document_build);
    g_test_add_func("/html/document-rtl", test_document_rtl);

    return g_test_run();
}
