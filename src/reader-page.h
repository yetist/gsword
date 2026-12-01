/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * reader-page.h: scripture reader page for the gsword window
 */

#ifndef GSWORD_READER_PAGE_H
#define GSWORD_READER_PAGE_H 1

#include "gsword-page.h"
#include "reader-history.h"

G_BEGIN_DECLS

G_DECLARE_FINAL_TYPE(GswordReaderPage, gsword_reader_page, GSWORD,
                     READER_PAGE, GswordPage)
typedef struct _GswordStudyPanel GswordStudyPanel;

GswordReaderPage *gsword_reader_page_new(GswordWindow *window);
GtkWidget *gsword_reader_page_widget(GswordReaderPage *page);
GswordStudyPanel *gsword_reader_page_get_study_panel(GswordReaderPage *page);
void gsword_reader_page_refresh(GswordReaderPage *page);
void gsword_reader_page_set_show_strongs(GswordReaderPage *page,
                                          gboolean show);
void gsword_reader_page_set_show_headings(GswordReaderPage *page,
                                          gboolean show);
void gsword_reader_page_scroll_to_active(GswordReaderPage *page);
void gsword_reader_page_show_find(GswordReaderPage *page);
void gsword_reader_page_select_range(GswordReaderPage *page,
                                      gint anchor, gint verse);
gboolean gsword_reader_page_set_key_text(GswordReaderPage *page,
                                          const gchar *text);
void gsword_reader_page_sync_context(GswordReaderPage *page);
void gsword_reader_page_update_favorite(GswordReaderPage *page);
void gsword_reader_page_set_initial_key(GswordReaderPage *page);
void gsword_reader_page_begin_reference_edit(GswordReaderPage *page);
void gsword_reader_page_activate_reference(GswordReaderPage *page);
void gsword_reader_page_copy(GswordReaderPage *page);
void gsword_reader_page_copy_verse(GswordReaderPage *page);
void gsword_reader_page_copy_range(GswordReaderPage *page);
void gsword_reader_page_copy_result(GswordReaderPage *page,
                                    const gchar *text);
void gsword_reader_page_copy_chapter(GswordReaderPage *page);
void gsword_reader_page_set_focus_mode(GswordReaderPage *page,
                                        gboolean focus);
gint gsword_reader_page_get_paragraph_spacing(GswordReaderPage *page);
void gsword_reader_page_set_paragraph_spacing(GswordReaderPage *page,
                                              gint spacing);
gint gsword_reader_page_get_reading_width(GswordReaderPage *page);
void gsword_reader_page_set_reading_width(GswordReaderPage *page,
                                          gint width);
void gsword_reader_page_toggle_highlight(GswordReaderPage *page);
gchar *gsword_reader_page_current_reference(GswordReaderPage *page);
gchar *gsword_reader_page_current_start_reference(GswordReaderPage *page);
gchar *gsword_reader_page_current_osis_range(GswordReaderPage *page);
gchar *gsword_reader_page_current_storage_key(GswordReaderPage *page);
gchar *gsword_reader_page_current_display_key(GswordReaderPage *page);

gboolean gsword_reader_page_history_can_back(GswordReaderPage *page);
gboolean gsword_reader_page_history_can_forward(GswordReaderPage *page);
gboolean gsword_reader_page_history_back(GswordReaderPage *page);
gboolean gsword_reader_page_history_forward(GswordReaderPage *page);
gboolean gsword_reader_page_history_jump(GswordReaderPage *page,
                                          guint index);
void gsword_reader_page_history_clear(GswordReaderPage *page);
guint gsword_reader_page_history_count(GswordReaderPage *page);
gint gsword_reader_page_history_current(GswordReaderPage *page);
const GswordReaderHistoryEntry *gsword_reader_page_history_entry(
    GswordReaderPage *page, guint index);

G_END_DECLS

#endif /* GSWORD_READER_PAGE_H */
