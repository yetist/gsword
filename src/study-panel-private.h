/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * study-panel-private.h: shared study panel state
 *
 * This file is part of gsword.
 */

#ifndef GSWORD_STUDY_PANEL_PRIVATE_H
#define GSWORD_STUDY_PANEL_PRIVATE_H 1

#include "study-panel.h"
#include "gsword-content-view.h"
#include "gsword-strong.h"

G_BEGIN_DECLS

typedef struct {
    gchar *module;
    gchar *key;
} LexiconHistoryEntry;

typedef enum {
    STUDY_VIEW_COMMENTARY,
    STUDY_VIEW_LEXICON,
    STUDY_VIEW_ORIGINAL
} StudyViewKind;

struct _GswordStudyPanel {
    GswordWindow *window;
    GtkWidget *root;
    GtkToggleButton *toggle;
    GtkCheckButton *follow_toggle;
    GtkNotebook *notebook;
    GtkWidget *tab_labels[3];
    gboolean compact_tabs;
    GtkLabel *commentary_context;
    gboolean commentary_follow;
    gchar *pinned_commentary_key;
    GtkWidget *commentary_host;
    GswordContentView *commentary_view;
    gboolean commentary_dirty;
    gboolean study_dirty;
    GtkWidget *commentary_action;
    GtkListBox *strongs_list;
    GtkWidget *lexicon_host;
    GswordContentView *lexicon_view;
    GtkDropDown *lexicon_selector;
    GtkStringList *lexicon_names;
    GtkEntry *lexicon_entry;
    GtkLabel *lexicon_context;
    GtkLabel *lexicon_word;
    GtkLabel *lexicon_definition;
    GtkDropDown *original_selector;
    GtkStringList *original_names;
    GtkLabel *original_context;
    GtkToggleButton *original_interlinear;
    GtkButton *original_copy;
    GtkButton *original_action;
    gboolean original_interlinear_active;
    GtkWidget *original_host;
    GswordContentView *original_view;
    gchar *original_name;
    gchar *original_language;
    GtkButton *lexicon_back;
    GtkButton *lexicon_forward;
    GtkButton *lexicon_find;
    GtkButton *lexicon_copy;
    GtkButton *lexicon_original;
    GtkMenuButton *lexicon_history_button;
    GtkListBox *lexicon_history_list;
    GPtrArray *lexicon_history;
    gint lexicon_history_index;
    gboolean lexicon_history_navigating;
    gchar *commentary_name;
    gchar *lexicon_name;
    GswordStrongKeyStyle lexicon_key_style;
    gchar *pending_commentary_target;
    GswModule *commentary_module;
    GswModule *lexicon_module;
    GswModule *original_module;
};

void gsword_study_panel_configure_module(GswModule *module);
void gsword_study_panel_register_resources(GswordStudyPanel *panel);
gchar *gsword_study_panel_find_lexicon_for_language(
    GswordStudyPanel *panel, GswordStrongLanguage language);
gboolean gsword_study_panel_module_matches_language(
    GswModule *module, GswordStrongLanguage language);
void gsword_study_panel_apply_original_module(GswordStudyPanel *panel,
                                              const gchar *name,
                                              gboolean save_settings);
void gsword_study_panel_update_original(GswordStudyPanel *panel);

GswordStrongLanguage gsword_study_panel_module_info_strong_language(
    GswModuleInfo *info);
GswordStrongKeyStyle gsword_study_panel_detect_module_key_style(
    GswModule *module);
void gsword_study_panel_ensure_modules(GswordStudyPanel *panel);
GswordContentView *gsword_study_panel_ensure_view(GswordStudyPanel *panel,
                                                   StudyViewKind kind);
void apply_lexicon_module(GswordStudyPanel *panel, const gchar *name,
                          gboolean save_settings, gboolean sync_selector);
void lexicon_lookup(GswordStudyPanel *panel);
void load_lexicon_history(GswordStudyPanel *panel, GSettings *settings);
void rebuild_lexicon_history_list(GswordStudyPanel *panel);
void update_lexicon_context(GswordStudyPanel *panel, const gchar *key);
void on_lexicon_history_activated(GtkListBox *list, GtkListBoxRow *row,
                                  gpointer user_data);
void on_lexicon_find(GtkButton *button, gpointer user_data);
void on_lexicon_original(GtkButton *button, gpointer user_data);
void on_lexicon_copy(GtkButton *button, gpointer user_data);
void on_lexicon_back(GtkButton *button, gpointer user_data);
void on_lexicon_forward(GtkButton *button, gpointer user_data);

void gsword_study_panel_update_commentary(GswordStudyPanel *panel,
                                          const gchar *commentary_key);
void on_commentary_load_changed(GswordContentView *view, gboolean finished,
                                gpointer user_data);
void gsword_study_panel_update_strongs(GswordStudyPanel *panel,
                                       GswModule *module);
void on_strongs_selected(GtkListBox *list, GtkListBoxRow *row,
                         gpointer user_data);

G_END_DECLS

#endif /* GSWORD_STUDY_PANEL_PRIVATE_H */
