/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * markdown.c: Markdown to safe HTML conversion
 *
 * This file is part of gsword.
 */

#include "markdown.h"
#include "gsword-html-sanitizer.h"

#include <cmark.h>

#include <stdlib.h>
#include <string.h>

gchar *
gsword_markdown_to_html(const gchar *markdown)
{
    gchar *html;
    gchar *safe;

    if (markdown == NULL)
        markdown = "";
    html = cmark_markdown_to_html(markdown, strlen(markdown),
                                  CMARK_OPT_SAFE);
    if (html == NULL)
        return g_strdup("");
    safe = gsword_html_sanitize(html);
    free(html);
    return safe;
}
