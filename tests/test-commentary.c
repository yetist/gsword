/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-commentary.c: commentary milestone conversion tests
 */

#include "gsword-commentary.h"

#include <glib.h>
#include <string.h>

static guint
count_substring(const gchar *text, const gchar *needle)
{
    guint count = 0;
    const gchar *p = text;

    while ((p = strstr(p, needle)) != NULL) {
        count++;
        p += strlen(needle);
    }
    return count;
}

static void
test_commentary_sections(void)
{
    const gchar *input =
        "<div annotateRef=\"John.3.16\" annotateType=\"commentary\" "
        "sID=\"gen2242\" type=\"section\"/>"
        "<div sID=\"gen2243\" type=\"paragraph\"/>"
        "Text <b>bold</b>."
        "<div eID=\"gen2243\" type=\"paragraph\"/>"
        "<div annotateRef=\"John.3.16\" annotateType=\"commentary\" "
        "eID=\"gen2242\" type=\"section\"/>";
    gchar *output = gsword_commentary_format_html(input);

    g_assert_nonnull(strstr(output, "<details class=\"commentary-section\""));
    g_assert_nonnull(strstr(output, " open>"));
    g_assert_nonnull(strstr(output, "<summary>"));
    g_assert_nonnull(strstr(output, "id=\"c-gen2242\""));
    g_assert_nonnull(strstr(output,
        "href=\"gsword://verse/John.3.16\""));
    g_assert_nonnull(strstr(output, ">John 3:16</a>"));
    g_assert_nonnull(strstr(output, "Text <b>bold</b>."));
    g_assert_null(strstr(output, "sID="));
    g_assert_null(strstr(output, "eID="));
    g_assert_null(strstr(output, "gen2243"));
    g_assert_cmpuint(count_substring(output, "</details>"), ==, 1);

    g_free(output);
}

static void
test_commentary_range(void)
{
    const gchar *input =
        "<div annotateRef=\"John.3.16-John.3.21\" "
        "sID=\"range1\" type=\"section\"/>Text"
        "<div eID=\"range1\" type=\"section\"/>";
    gchar *output = gsword_commentary_format_html(input);

    g_assert_nonnull(strstr(output, "John 3:16 – John 3:21"));
    g_free(output);
}

static void
test_commentary_rejects_bad_reference(void)
{
    const gchar *input =
        "<div annotateRef=\"javascript:alert(1)\" "
        "sID=\"bad\" type=\"section\"/>Text"
        "<div eID=\"bad\" type=\"section\"/>";
    gchar *output = gsword_commentary_format_html(input);

    g_assert_null(strstr(output, "javascript"));
    g_assert_nonnull(strstr(output, "commentary-section"));
    g_assert_nonnull(strstr(output, "Text"));
    g_free(output);
}

static void
test_commentary_plain_html(void)
{
    gchar *output = gsword_commentary_format_html("<p>Plain <b>text</b></p>");

    g_assert_cmpstr(output, ==, "<p>Plain <b>text</b></p>");
    g_free(output);

    output = gsword_commentary_format_html(NULL);
    g_assert_cmpstr(output, ==, "");
    g_free(output);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);

    g_test_add_func("/commentary/sections", test_commentary_sections);
    g_test_add_func("/commentary/range", test_commentary_range);
    g_test_add_func("/commentary/bad-reference",
                    test_commentary_rejects_bad_reference);
    g_test_add_func("/commentary/plain-html", test_commentary_plain_html);

    return g_test_run();
}
