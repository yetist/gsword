/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-copy.c: reader verse and chapter copying for the HTML reader
 */

#include "reader-page-private.h"
#include "window-private.h"

#include <glib/gi18n.h>
#include <string.h>

static void
copy_text_to_clipboard(GswordReaderPage *page, const gchar *text)
{
    GdkClipboard *clipboard =
        gtk_widget_get_clipboard(GTK_WIDGET(READER_WINDOW(page)));

    gdk_clipboard_set_text(clipboard, text != NULL ? text : "");
    gsword_window_toast(READER_WINDOW(page), _("Copied to clipboard"));
}

void
gsword_reader_page_copy_verse(GswordReaderPage *page)
{
    GswordWindow *window;
    GswModule *module;
    GError *error = NULL;
    gchar *text;
    gchar *display;

    if (page == NULL)
        return;
    window = READER_WINDOW(page);
    module = gsword_window_get_module(window);
    if (module == NULL)
        return;
    text = gsw_module_get_text(module, &error);
    if (text == NULL || *text == '\0') {
        g_clear_error(&error);
        g_free(text);
        return;
    }
    display = gsword_window_current_display_key(window);
    {
        gchar *copied = g_strdup_printf("%s\n\n%s",
                                        display != NULL ? display : "",
                                        text);

        copy_text_to_clipboard(page, copied);
        g_free(copied);
    }
    g_free(display);
    g_free(text);
    g_clear_error(&error);
}

void
gsword_reader_page_copy_result(GswordReaderPage *page, const gchar *text)
{
    if (page == NULL || text == NULL || *text == '\0')
        return;
    if (strlen(text) > 200000)
        return;
    copy_text_to_clipboard(page, text);
}

void
gsword_reader_page_copy_range(GswordReaderPage *page)
{
    gint first;
    gint last;
    gchar *script;

    if (page == NULL || page->html_view == NULL)
        return;
    if (!page->range_active || page->range_start < 1 || page->range_end < 1)
        return;
    first = MIN(page->range_start, page->range_end);
    last = MAX(page->range_start, page->range_end);
    if (first == last) {
        gsword_reader_page_copy_verse(page);
        return;
    }
    script = g_strdup_printf(
        "(function(){"
        "var parts=[];"
        "for(var v=%d;v<=%d;v++){"
        "var el=document.getElementById('v'+v);"
        "if(!el)continue;"
        "var clone=el.cloneNode(true);"
        "clone.querySelectorAll('.gsw-strongs,.gsword-commentary-marker,"
        ".gsword-verse-number').forEach(function(n){n.remove();});"
        "var text=(clone.innerText||clone.textContent||'')"
        ".replace(/\\s+/g,' ').trim();"
        "if(text)parts.push(v+'. '+text);"
        "}"
        "if(!parts.length)return;"
        "var title=document.querySelector('.gsword-chapter-title');"
        "var header=title?(title.innerText||title.textContent||'').trim():'';"
        "var body=parts.join('\\n');"
        "window.webkit.messageHandlers.gsword.postMessage("
        "'copy-result:'+(header?header+'\\n\\n':'')+body);"
        "})()", first, last);
    gsword_content_view_evaluate_javascript(page->html_view, script);
    g_free(script);
}

void
gsword_reader_page_copy(GswordReaderPage *page)
{
    if (page == NULL || page->html_view == NULL)
        return;
    gsword_content_view_copy_selection(page->html_view);
    gsword_window_toast(READER_WINDOW(page), _("Copied to clipboard"));
}

void
gsword_reader_page_copy_chapter(GswordReaderPage *page)
{
    gchar *text;

    if (page == NULL || page->html_view == NULL)
        return;
    text = gsword_content_view_dup_text(page->html_view);
    if (text != NULL && *text != '\0')
        copy_text_to_clipboard(page, text);
    g_free(text);
}
