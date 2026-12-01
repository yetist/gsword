/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * test-markdown.c: Markdown conversion tests
 */

#include "markdown.h"

#include <glib.h>
#include <string.h>

static void
test_markdown_structure(void)
{
    gchar *html = gsword_markdown_to_html(
        "# Heading\n\n"
        "Some **bold** and *italic* text.\n\n"
        "- one\n"
        "- two\n\n"
        "> quote\n\n"
        "`code`\n");

    g_assert_nonnull(strstr(html, "<h1"));
    g_assert_nonnull(strstr(html, "<strong>bold</strong>"));
    g_assert_nonnull(strstr(html, "<em>italic</em>"));
    g_assert_nonnull(strstr(html, "<ul>"));
    g_assert_nonnull(strstr(html, "<li>one</li>"));
    g_assert_nonnull(strstr(html, "<blockquote>"));
    g_assert_nonnull(strstr(html, "<code>code</code>"));
    g_free(html);
}

static void
test_markdown_safety(void)
{
    gchar *html = gsword_markdown_to_html(
        "<script>alert(1)</script>\n\n"
        "[bad](javascript:alert(1))\n\n"
        "<img src=\"https://example.com/tracker.png\">\n");

    g_assert_null(strstr(html, "<script"));
    g_assert_null(strstr(html, "javascript:"));
    g_assert_null(strstr(html, "tracker.png"));
    g_free(html);
}

int
main(int argc, char **argv)
{
    g_test_init(&argc, &argv, NULL);
    g_test_add_func("/markdown/structure", test_markdown_structure);
    g_test_add_func("/markdown/safety", test_markdown_safety);
    return g_test_run();
}
