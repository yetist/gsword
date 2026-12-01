/* SPDX-License-Identifier: GPL-2.0-or-later */
/* SPDX-FileCopyrightText: Copyright (c) 2026 Xiaotian Wu <yetist@gmail.com> */
/*
 * gsword-reference-chooser.c: standalone book/chapter reference chooser
 */

#include "gsword-reference-chooser.h"
#include "gsword-ui.h"

#include <glib/gi18n.h>
#include <string.h>

#define GSWORD_NUMBER_COLUMNS 10
#define GSWORD_NUMBER_BUTTON_WIDTH 40
#define GSWORD_NUMBER_BUTTON_HEIGHT 32
#define GSWORD_NUMBER_GRID_SPACING 4
/* 60 of 66 KJV books have at most 40 chapters: ceil(40/10) == 4 rows. */
#define GSWORD_CHAPTER_GRID_ROWS 4
#define GSWORD_NUMBER_GRID_WIDTH \
    (GSWORD_NUMBER_COLUMNS * GSWORD_NUMBER_BUTTON_WIDTH + \
     (GSWORD_NUMBER_COLUMNS - 1) * GSWORD_NUMBER_GRID_SPACING)
#define GSWORD_NUMBER_SCROLL_WIDTH (GSWORD_NUMBER_GRID_WIDTH + 16)
#define GSWORD_NUMBER_GRID_HEIGHT \
    (GSWORD_CHAPTER_GRID_ROWS * GSWORD_NUMBER_BUTTON_HEIGHT + \
     (GSWORD_CHAPTER_GRID_ROWS - 1) * GSWORD_NUMBER_GRID_SPACING)
#define GSWORD_PATH_HEIGHT 32
#define GSWORD_PATH_BOOK_WIDTH 140
#define GSWORD_PATH_CHAPTER_WIDTH 52
#define GSWORD_PATH_VERSE_WIDTH 44
#define GSWORD_COMPACT_BOOK_WIDTH 96
#define GSWORD_COMPACT_CHAPTER_WIDTH 48
#define GSWORD_COMPACT_VERSE_WIDTH 40
#define GSWORD_POPOVER_MARGIN 8
#define GSWORD_BOOK_PANE_WIDTH 240
#define GSWORD_BOOK_NOTEBOOK_WIDTH 230
#define GSWORD_BOOK_NOTEBOOK_HEIGHT 320

typedef struct {
    gint index;
    gint testament;
    gint chapter_max;
    gchar *osis;
    gchar *name;
    gchar *abbrev;
} GswordBookInfo;

typedef struct {
    GswordReferenceChooser *self;
    GtkEntry *entry;
    GtkEntry *filter_entry;
    GtkWidget *path_row;
    GtkWidget *edit_row;
    GtkButton *apply_button;
    GtkButton *cancel_button;
    GtkButton *book_button;
    GtkLabel *book_label;
    GtkButton *chapter_button;
    GtkLabel *chapter_label;
    GtkLabel *colon_label;
    GtkButton *verse_button;
    GtkLabel *verse_label;
    GtkButton *prev_book_button;
    GtkButton *next_book_button;
    GtkButton *prev_chapter_button;
    GtkButton *next_chapter_button;
    GtkButton *prev_verse_button;
    GtkButton *next_verse_button;
    GtkButton *edit_button;
    GtkPopover *popover;
    GtkNotebook *book_notebook;
    GtkListBox *book_lists[2];
    GtkGrid *chapter_grid;
    GtkGrid *verse_grid;
    GtkLabel *hint;
    GtkLabel *edit_error;
    GswVersification *v11n;
    gchar *versification_name;
    gchar *locale;
    GPtrArray *books;
    gint book;
    gint chapter;
    gint verse;
    gint verse_end;
    gboolean updating;
    gboolean editing;
    gboolean compact;
} GswordReferenceChooserPrivate;

struct _GswordReferenceChooser {
    GtkBox parent_instance;
};

static void update_navigation_labels(GswordReferenceChooser *self);
static void set_edit_mode(GswordReferenceChooser *self, gboolean editing);
static void on_entry_activate(GtkEntry *entry, gpointer user_data);
static void populate_verse_buttons(GswordReferenceChooserPrivate *priv);
static gint get_verse_max(GswordReferenceChooserPrivate *priv, gint chapter);
static void update_grid_highlight(GtkGrid *grid, const gchar *key, gint value);
static void update_book_highlight(GswordReferenceChooserPrivate *priv);
static void set_reference_internal(GswordReferenceChooser *self, gint book,
                                   gint chapter, gint verse, gboolean emit);
static void set_reference_range_internal(GswordReferenceChooser *self,
                                         gint book, gint chapter, gint verse,
                                         gint verse_end, gboolean emit);

G_DEFINE_TYPE_WITH_PRIVATE(GswordReferenceChooser,
                           gsword_reference_chooser, GTK_TYPE_BOX)

enum {
    SIGNAL_CHANGED,
    SIGNAL_ACTIVATE,
    N_SIGNALS
};

static guint signals[N_SIGNALS];

static GswordReferenceChooserPrivate *
chooser_priv(GswordReferenceChooser *self)
{
    return gsword_reference_chooser_get_instance_private(self);
}

static void
book_info_free(gpointer data)
{
    GswordBookInfo *book = data;

    if (book == NULL)
        return;
    g_free(book->osis);
    g_free(book->name);
    g_free(book->abbrev);
    g_free(book);
}

static const gchar *
book_display_name(GswordReferenceChooserPrivate *priv, gint book)
{
    GswordBookInfo *info;

    if (priv->books == NULL || book < 0 ||
        book >= (gint)priv->books->len)
        return "";
    info = g_ptr_array_index(priv->books, book);
    return info->name != NULL ? info->name : info->osis;
}

static const gchar *
book_osis(GswordReferenceChooserPrivate *priv, gint book)
{
    GswordBookInfo *info;

    if (priv->books == NULL || book < 0 ||
        book >= (gint)priv->books->len)
        return NULL;
    info = g_ptr_array_index(priv->books, book);
    return info->osis;
}

static void
update_reference_text(GswordReferenceChooserPrivate *priv,
                      gboolean update_filter)
{
    gchar *text;

    if (priv->verse_end > priv->verse)
        text = g_strdup_printf("%s %d:%d-%d",
                               book_display_name(priv, priv->book),
                               priv->chapter, priv->verse, priv->verse_end);
    else
        text = g_strdup_printf("%s %d:%d",
                               book_display_name(priv, priv->book),
                               priv->chapter, priv->verse);
    priv->updating = TRUE;
    gtk_editable_set_text(GTK_EDITABLE(priv->entry), text);
    if (update_filter && priv->filter_entry != NULL)
        gtk_editable_set_text(GTK_EDITABLE(priv->filter_entry), text);
    priv->updating = FALSE;
    g_free(text);
}

static gboolean
book_matches_filter(GswordBookInfo *book, GPtrArray *filter)
{
    guint i;

    if (filter == NULL || filter->len == 0)
        return TRUE;
    for (i = 0; i < filter->len; i++) {
        if (g_strcmp0(book->osis, g_ptr_array_index(filter, i)) == 0)
            return TRUE;
    }
    return FALSE;
}

static void
clear_book_rows(GtkListBox *list)
{
    while (gtk_widget_get_first_child(GTK_WIDGET(list)) != NULL) {
        gtk_list_box_remove(list,
                            gtk_widget_get_first_child(GTK_WIDGET(list)));
    }
}

static void
populate_book_list(GswordReferenceChooserPrivate *priv, GPtrArray *filter)
{
    guint i;
    gint first_page = -1;
    gint current_page = -1;
    gboolean current_selected = FALSE;

    if (priv->book_lists[0] == NULL || priv->book_lists[1] == NULL)
        return;
    priv->updating = TRUE;
    clear_book_rows(priv->book_lists[0]);
    clear_book_rows(priv->book_lists[1]);
    for (i = 0; i < priv->books->len; i++) {
        GswordBookInfo *book = g_ptr_array_index(priv->books, i);
        GtkListBox *list;
        GtkWidget *row;
        GtkWidget *box;
        GtkWidget *name;
        GtkWidget *abbrev;

        if (!book_matches_filter(book, filter))
            continue;
        list = priv->book_lists[book->testament - 1];
        if (first_page < 0)
            first_page = book->testament - 1;
        row = gtk_list_box_row_new();
        box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        name = gtk_label_new(book->name != NULL ? book->name : book->osis);
        abbrev = gtk_label_new(book->abbrev != NULL ? book->abbrev : "");
        gtk_label_set_xalign(GTK_LABEL(name), 0.0f);
        gtk_widget_set_hexpand(name, TRUE);
        gtk_label_set_xalign(GTK_LABEL(abbrev), 1.0f);
        gtk_widget_add_css_class(abbrev, "dim-label");
        gtk_box_append(GTK_BOX(box), name);
        gtk_box_append(GTK_BOX(box), abbrev);
        gsword_ui_set_margins(box, 4, 4, 8, 8);
        gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
        g_object_set_data(G_OBJECT(row), "book-index",
                          GINT_TO_POINTER(book->index + 1));
        if (book->index == priv->book)
            gtk_widget_add_css_class(row, "gsword-current-book");
        gtk_list_box_append(list, row);
        if (book->index == priv->book) {
            current_page = book->testament - 1;
            current_selected = TRUE;
        }
    }
    if (priv->book_notebook != NULL) {
        gint page = current_selected ? current_page
                   : current_page >= 0 ? current_page
                   : first_page >= 0 ? first_page : 0;

        gtk_notebook_set_current_page(priv->book_notebook, page);
    }
    priv->updating = FALSE;
}

static void
clear_chapter_buttons(GswordReferenceChooserPrivate *priv)
{
    GtkWidget *child;

    while ((child = gtk_widget_get_first_child(
                GTK_WIDGET(priv->chapter_grid))) != NULL)
        gtk_grid_remove(priv->chapter_grid, child);
}

static void
on_chapter_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    gint chapter = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),
                                                      "chapter"));

    if (priv->updating || chapter < 1)
        return;
    priv->chapter = chapter;
    priv->verse = 1;
    priv->verse_end = 0;
    update_reference_text(priv, TRUE);
    populate_book_list(priv, NULL);
    update_grid_highlight(priv->chapter_grid, "chapter", chapter);
    populate_verse_buttons(priv);
    update_navigation_labels(self);
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
}

static GtkWidget *
make_number_button(const gchar *text)
{
    GtkWidget *button = gtk_button_new();
    GtkWidget *label = gtk_label_new(text);

    gtk_label_set_width_chars(GTK_LABEL(label), 3);
    gtk_label_set_xalign(GTK_LABEL(label), 0.5f);
    gtk_button_set_child(GTK_BUTTON(button), label);
    gtk_widget_add_css_class(button, "gsword-number-button");
    gtk_widget_set_size_request(button, GSWORD_NUMBER_BUTTON_WIDTH,
                               GSWORD_NUMBER_BUTTON_HEIGHT);
    gtk_widget_set_hexpand(button, FALSE);
    gtk_widget_set_vexpand(button, FALSE);
    gtk_widget_set_halign(button, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(button, GTK_ALIGN_CENTER);
    return button;
}

static void
populate_chapter_buttons(GswordReferenceChooserPrivate *priv)
{
    GswordBookInfo *book;
    gint chapter;

    if (priv->chapter_grid == NULL || priv->books == NULL ||
        priv->book < 0 || priv->book >= (gint)priv->books->len)
        return;
    book = g_ptr_array_index(priv->books, priv->book);
    priv->updating = TRUE;
    clear_chapter_buttons(priv);
    for (chapter = 1; chapter <= book->chapter_max; chapter++) {
        gchar *label = g_strdup_printf("%d", chapter);
        GtkWidget *button = make_number_button(label);

        g_free(label);
        g_object_set_data(G_OBJECT(button), "chapter",
                          GINT_TO_POINTER(chapter));
        g_signal_connect(button, "clicked",
                         G_CALLBACK(on_chapter_clicked), priv->self);
        if (chapter == priv->chapter)
            gtk_widget_add_css_class(button, "suggested-action");
        gtk_grid_attach(priv->chapter_grid, button,
                        (chapter - 1) % GSWORD_NUMBER_COLUMNS,
                        (chapter - 1) / GSWORD_NUMBER_COLUMNS, 1, 1);
    }
    priv->updating = FALSE;
}

static void
update_navigation_labels(GswordReferenceChooser *self)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    gchar *chapter_text;
    gchar *verse_text;
    gint verse_max;

    if (priv->book_button == NULL || priv->chapter_button == NULL ||
        priv->verse_button == NULL || priv->books == NULL ||
        priv->books->len == 0)
        return;
    gtk_label_set_width_chars(priv->book_label, priv->compact ? 6 : 12);
    gtk_label_set_width_chars(priv->chapter_label, 3);
    gtk_label_set_width_chars(priv->verse_label,
                              priv->verse_end > priv->verse ? 4 : 2);
    gtk_widget_set_size_request(
        GTK_WIDGET(priv->book_button),
        priv->compact ? GSWORD_COMPACT_BOOK_WIDTH : GSWORD_PATH_BOOK_WIDTH,
        GSWORD_PATH_HEIGHT);
    gtk_widget_set_size_request(
        GTK_WIDGET(priv->chapter_button),
        priv->compact ? GSWORD_COMPACT_CHAPTER_WIDTH
                      : GSWORD_PATH_CHAPTER_WIDTH,
        GSWORD_PATH_HEIGHT);
    gtk_widget_set_size_request(
        GTK_WIDGET(priv->verse_button),
        priv->verse_end > priv->verse
            ? (priv->compact ? GSWORD_COMPACT_VERSE_WIDTH + 18
                             : GSWORD_PATH_VERSE_WIDTH + 18)
            : (priv->compact ? GSWORD_COMPACT_VERSE_WIDTH
                             : GSWORD_PATH_VERSE_WIDTH),
        GSWORD_PATH_HEIGHT);
    gtk_label_set_text(priv->book_label,
                       book_display_name(priv, priv->book));
    chapter_text = g_strdup_printf("%d", priv->chapter);
    if (priv->verse_end > priv->verse)
        verse_text = g_strdup_printf("%d-%d", priv->verse, priv->verse_end);
    else
        verse_text = g_strdup_printf("%d", priv->verse);
    gtk_label_set_text(priv->chapter_label, chapter_text);
    gtk_label_set_text(priv->verse_label, verse_text);
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->book_button),
                                book_display_name(priv, priv->book));
    g_free(chapter_text);
    g_free(verse_text);

    verse_max = get_verse_max(priv, priv->chapter);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->prev_book_button),
                             priv->book > 0);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->next_book_button),
                             priv->book + 1 < (gint)priv->books->len);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->prev_chapter_button),
                             priv->book > 0 || priv->chapter > 1);
    gtk_widget_set_sensitive(GTK_WIDGET(priv->prev_verse_button),
                             priv->book > 0 || priv->chapter > 1 ||
                             priv->verse > 1);
    {
        GswordBookInfo *book = g_ptr_array_index(priv->books, priv->book);

        gtk_widget_set_sensitive(GTK_WIDGET(priv->next_chapter_button),
                                 priv->chapter < book->chapter_max ||
                                 priv->book + 1 <
                                 (gint)priv->books->len);
        gtk_widget_set_sensitive(GTK_WIDGET(priv->next_verse_button),
                                 priv->verse < verse_max ||
                                 priv->chapter < book->chapter_max ||
                                 priv->book + 1 <
                                 (gint)priv->books->len);
    }
    if (priv->book_notebook != NULL)
        gtk_notebook_set_current_page(
            priv->book_notebook,
            ((GswordBookInfo *)g_ptr_array_index(
                priv->books, priv->book))->testament - 1);
}

static gint
get_verse_max(GswordReferenceChooserPrivate *priv, gint chapter)
{
    GswBook *book;

    if (priv->v11n == NULL || priv->books == NULL ||
        priv->book < 0 || priv->book >= (gint)priv->books->len ||
        chapter < 1)
        return 0;
    book = gsw_versification_get_book(priv->v11n, priv->book);
    return book != NULL ? gsw_book_get_verse_max(book, chapter) : 0;
}

static void
clear_verse_buttons(GswordReferenceChooserPrivate *priv)
{
    GtkWidget *child;

    while ((child = gtk_widget_get_first_child(
                GTK_WIDGET(priv->verse_grid))) != NULL)
        gtk_grid_remove(priv->verse_grid, child);
}

static void
on_verse_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    gint verse = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(button),
                                                    "verse"));

    if (priv->updating || verse < 1)
        return;
    priv->verse = verse;
    priv->verse_end = 0;
    update_reference_text(priv, TRUE);
    update_navigation_labels(self);
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
    g_signal_emit(self, signals[SIGNAL_ACTIVATE], 0);
    set_edit_mode(self, FALSE);
}

static void
populate_verse_buttons(GswordReferenceChooserPrivate *priv)
{
    gint verse_max;
    gint verse;

    if (priv->verse_grid == NULL)
        return;
    verse_max = get_verse_max(priv, priv->chapter);
    priv->updating = TRUE;
    clear_verse_buttons(priv);
    for (verse = 1; verse <= verse_max; verse++) {
        gchar *label = g_strdup_printf("%d", verse);
        GtkWidget *button = make_number_button(label);

        g_free(label);
        g_object_set_data(G_OBJECT(button), "verse",
                          GINT_TO_POINTER(verse));
        g_signal_connect(button, "clicked",
                         G_CALLBACK(on_verse_clicked), priv->self);
        if (verse == priv->verse)
            gtk_widget_add_css_class(button, "suggested-action");
        gtk_grid_attach(priv->verse_grid, button,
                        (verse - 1) % GSWORD_NUMBER_COLUMNS,
                        (verse - 1) / GSWORD_NUMBER_COLUMNS, 1, 1);
    }
    priv->updating = FALSE;
}

static void
update_grid_highlight(GtkGrid *grid, const gchar *key, gint value)
{
    GtkWidget *child;

    for (child = gtk_widget_get_first_child(GTK_WIDGET(grid));
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        gint candidate = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child),
                                                            key));

        if (candidate == value)
            gtk_widget_add_css_class(child, "suggested-action");
        else
            gtk_widget_remove_css_class(child, "suggested-action");
    }
}

static GtkWidget *
find_grid_button(GtkGrid *grid, const gchar *key, gint value)
{
    GtkWidget *child;

    for (child = gtk_widget_get_first_child(GTK_WIDGET(grid));
         child != NULL;
         child = gtk_widget_get_next_sibling(child)) {
        if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child), key)) == value)
            return child;
    }
    return NULL;
}

static void
update_book_highlight(GswordReferenceChooserPrivate *priv)
{
    guint i;

    for (i = 0; i < 2; i++) {
        GtkWidget *row;

        for (row = gtk_widget_get_first_child(
                    GTK_WIDGET(priv->book_lists[i]));
             row != NULL;
             row = gtk_widget_get_next_sibling(row)) {
            gint index = GPOINTER_TO_INT(
                g_object_get_data(G_OBJECT(row), "book-index")) - 1;

            if (index == priv->book)
                gtk_widget_add_css_class(row, "gsword-current-book");
            else
                gtk_widget_remove_css_class(row, "gsword-current-book");
        }
    }
}

static void
scroll_book_into_view(GswordReferenceChooserPrivate *priv)
{
    GtkListBox *list;
    GtkWidget *row = NULL;
    GtkWidget *scrolled;
    GtkAdjustment *adjustment;
    graphene_rect_t bounds;

    if (priv->books == NULL || priv->book < 0 ||
        priv->book >= (gint)priv->books->len || priv->book_notebook == NULL)
        return;
    list = priv->book_lists[
        ((GswordBookInfo *)g_ptr_array_index(priv->books, priv->book))
        ->testament - 1];
    if (list == NULL)
        return;
    {
        GtkWidget *child;

        for (child = gtk_widget_get_first_child(GTK_WIDGET(list));
             child != NULL; child = gtk_widget_get_next_sibling(child)) {
            if (GPOINTER_TO_INT(g_object_get_data(G_OBJECT(child),
                                                  "book-index")) - 1 ==
                priv->book) {
                row = child;
                break;
            }
        }
    }
    if (row == NULL)
        return;
    scrolled = gtk_widget_get_ancestor(GTK_WIDGET(list),
                                       GTK_TYPE_SCROLLED_WINDOW);
    if (scrolled == NULL)
        return;
    if (!gtk_widget_compute_bounds(row, GTK_WIDGET(list), &bounds))
        return;
    adjustment = gtk_scrolled_window_get_vadjustment(
        GTK_SCROLLED_WINDOW(scrolled));
    if (adjustment == NULL)
        return;
    {
        gdouble value = gtk_adjustment_get_value(adjustment);
        gdouble page = gtk_adjustment_get_page_size(adjustment);
        gdouble top = bounds.origin.y;
        gdouble bottom = bounds.origin.y + bounds.size.height;

        if (top < value)
            gtk_adjustment_set_value(adjustment, top);
        else if (bottom > value + page)
            gtk_adjustment_set_value(adjustment, bottom - page);
    }
}

static void
refresh_picker(GswordReferenceChooserPrivate *priv, gboolean rebuild_books)
{
    if (rebuild_books)
        populate_book_list(priv, NULL);
    populate_chapter_buttons(priv);
    populate_verse_buttons(priv);
    update_book_highlight(priv);
}

static void
refresh_visible_picker(GswordReferenceChooserPrivate *priv,
                       gboolean rebuild_books)
{
    if (priv->popover == NULL ||
        !gtk_widget_get_visible(GTK_WIDGET(priv->popover)))
        return;
    refresh_picker(priv, rebuild_books);
    scroll_book_into_view(priv);
}

static gboolean
on_book_list_key_pressed(GtkEventControllerKey *controller, guint keyval,
                         guint keycode, GdkModifierType state,
                         gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswordBookInfo *current;
    gint target = -1;
    gint page;
    guint i;

    (void)controller;
    (void)keycode;
    (void)state;
    if (priv->books == NULL || priv->books->len == 0)
        return FALSE;
    if (keyval != GDK_KEY_Up && keyval != GDK_KEY_Down)
        return FALSE;
    current = g_ptr_array_index(priv->books, priv->book);
    page = priv->book_notebook != NULL
         ? gtk_notebook_get_current_page(priv->book_notebook) : 0;
    if (current->testament - 1 != page) {
        for (i = 0; i < priv->books->len; i++) {
            GswordBookInfo *book = g_ptr_array_index(priv->books, i);

            if (book->testament - 1 != page)
                continue;
            if (target < 0)
                target = (gint)i;
            if (keyval == GDK_KEY_Up)
                target = (gint)i;
        }
    } else {
        target = priv->book + (keyval == GDK_KEY_Down ? 1 : -1);
    }
    if (target < 0 || target >= (gint)priv->books->len) {
        gtk_widget_grab_focus(GTK_WIDGET(
            priv->book_lists[current->testament - 1]));
        return TRUE;
    }
    set_reference_internal(self, target, priv->chapter, 1, FALSE);
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
    {
        GswordBookInfo *book = g_ptr_array_index(priv->books, target);

        update_book_highlight(priv);
        scroll_book_into_view(priv);
        gtk_widget_grab_focus(GTK_WIDGET(
            priv->book_lists[book->testament - 1]));
    }
    return TRUE;
}

static gboolean
on_chapter_key_pressed(GtkEventControllerKey *controller, guint keyval,
                       guint keycode, GdkModifierType state,
                       gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GtkRoot *root;
    GtkWidget *focus;
    gint chapter;
    gint target;
    GswordBookInfo *book;

    (void)controller;
    (void)keycode;
    (void)state;
    if (keyval == GDK_KEY_Down) {
        GtkWidget *button = find_grid_button(priv->verse_grid, "verse",
                                             priv->verse);

        if (button == NULL)
            button = find_grid_button(priv->verse_grid, "verse", 1);
        if (button != NULL)
            gtk_widget_grab_focus(button);
        return TRUE;
    }
    if (keyval != GDK_KEY_Left && keyval != GDK_KEY_Right)
        return FALSE;
    root = gtk_widget_get_root(GTK_WIDGET(priv->chapter_grid));
    focus = root != NULL ? gtk_root_get_focus(root) : NULL;
    if (focus == NULL)
        return FALSE;
    chapter = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(focus), "chapter"));
    if (chapter < 1)
        return FALSE;
    target = chapter + (keyval == GDK_KEY_Right ? 1 : -1);
    book = g_ptr_array_index(priv->books, priv->book);
    if (target < 1 || target > book->chapter_max)
        return TRUE;
    priv->chapter = target;
    priv->verse = 1;
    priv->verse_end = 0;
    update_reference_text(priv, TRUE);
    update_grid_highlight(priv->chapter_grid, "chapter", target);
    populate_verse_buttons(priv);
    update_navigation_labels(self);
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
    focus = find_grid_button(priv->chapter_grid, "chapter", target);
    if (focus != NULL)
        gtk_widget_grab_focus(focus);
    return TRUE;
}

static gboolean
on_verse_key_pressed(GtkEventControllerKey *controller, guint keyval,
                     guint keycode, GdkModifierType state,
                     gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GtkRoot *root;
    GtkWidget *focus;
    gint verse;
    gint target;
    gint verse_max;

    (void)controller;
    (void)keycode;
    (void)state;
    if (keyval == GDK_KEY_Up) {
        GtkWidget *button = find_grid_button(priv->chapter_grid, "chapter",
                                             priv->chapter);

        if (button != NULL)
            gtk_widget_grab_focus(button);
        return TRUE;
    }
    if (keyval != GDK_KEY_Left && keyval != GDK_KEY_Right)
        return FALSE;
    root = gtk_widget_get_root(GTK_WIDGET(priv->verse_grid));
    focus = root != NULL ? gtk_root_get_focus(root) : NULL;
    if (focus == NULL)
        return FALSE;
    verse = GPOINTER_TO_INT(g_object_get_data(G_OBJECT(focus), "verse"));
    if (verse < 1)
        return FALSE;
    verse_max = get_verse_max(priv, priv->chapter);
    target = verse + (keyval == GDK_KEY_Right ? 1 : -1);
    if (target < 1 || target > verse_max)
        return TRUE;
    priv->verse = target;
    priv->verse_end = 0;
    update_reference_text(priv, TRUE);
    update_grid_highlight(priv->verse_grid, "verse", target);
    update_navigation_labels(self);
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
    focus = find_grid_button(priv->verse_grid, "verse", target);
    if (focus != NULL)
        gtk_widget_grab_focus(focus);
    return TRUE;
}

static void
on_book_selected(GtkListBox *list, GtkListBoxRow *row, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    gpointer book_data;
    gint book;

    (void)list;
    if (row == NULL || priv->updating)
        return;
    book_data = g_object_get_data(G_OBJECT(row), "book-index");
    if (book_data == NULL)
        return;
    book = GPOINTER_TO_INT(book_data) - 1;
    if (book < 0 || book >= (gint)priv->books->len)
        return;
    priv->book = book;
    if (priv->chapter < 1)
        priv->chapter = 1;
    if (priv->chapter >
        ((GswordBookInfo *)g_ptr_array_index(priv->books, book))->chapter_max)
        priv->chapter = 1;
    priv->verse_end = 0;
    populate_chapter_buttons(priv);
    populate_verse_buttons(priv);
    update_navigation_labels(self);
    update_reference_text(priv, TRUE);
    gtk_widget_grab_focus(GTK_WIDGET(list));
}

static void
set_reference_range_internal(GswordReferenceChooser *self, gint book,
                             gint chapter, gint verse, gint verse_end,
                             gboolean emit)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswordBookInfo *info;
    gint verse_max = 0;

    if (priv->books == NULL || priv->books->len == 0)
        return;
    if (book < 0 || book >= (gint)priv->books->len)
        book = 0;
    info = g_ptr_array_index(priv->books, book);
    if (chapter < 1 || chapter > info->chapter_max)
        chapter = 1;
    {
        GswBook *vbook = gsw_versification_get_book(priv->v11n, book);

        verse_max = vbook != NULL
                  ? gsw_book_get_verse_max(vbook, chapter) : 0;
    }
    if (verse < 1 || (verse_max > 0 && verse > verse_max))
        verse = 1;
    if (verse_end > 0 && verse_end < verse) {
        gint swap = verse;

        verse = verse_end;
        verse_end = swap;
    }
    if (verse_end > verse_max)
        verse_end = verse_max;
    if (verse_end <= verse)
        verse_end = 0;

    priv->book = book;
    priv->chapter = chapter;
    priv->verse = verse;
    priv->verse_end = verse_end;
    update_reference_text(priv, FALSE);
    refresh_visible_picker(priv, FALSE);
    update_navigation_labels(self);
    if (emit)
        g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
}

static void
set_reference_internal(GswordReferenceChooser *self, gint book,
                       gint chapter, gint verse, gboolean emit)
{
    set_reference_range_internal(self, book, chapter, verse, 0, emit);
}

static void
emit_navigation(GswordReferenceChooser *self)
{
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
    g_signal_emit(self, signals[SIGNAL_ACTIVATE], 0);
}

static void
on_prev_book_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    (void)button;
    if (priv->books == NULL || priv->book <= 0)
        return;
    set_reference_internal(self, priv->book - 1, priv->chapter, 1, FALSE);
    emit_navigation(self);
}

static void
on_next_book_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    (void)button;
    if (priv->books == NULL || priv->book + 1 >= (gint)priv->books->len)
        return;
    set_reference_internal(self, priv->book + 1, priv->chapter, 1, FALSE);
    emit_navigation(self);
}

static void
on_prev_chapter_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswordBookInfo *book;
    gint target_book = priv->book;
    gint target_chapter;

    (void)button;
    if (priv->books == NULL || priv->books->len == 0)
        return;
    if (priv->chapter > 1) {
        target_chapter = priv->chapter - 1;
    } else if (priv->book > 0) {
        target_book = priv->book - 1;
        book = g_ptr_array_index(priv->books, target_book);
        target_chapter = book->chapter_max;
    } else {
        return;
    }
    set_reference_internal(self, target_book, target_chapter, 1, FALSE);
    emit_navigation(self);
}

static void
on_next_chapter_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswordBookInfo *book;
    gint target_book = priv->book;
    gint target_chapter;

    (void)button;
    if (priv->books == NULL || priv->books->len == 0)
        return;
    book = g_ptr_array_index(priv->books, priv->book);
    if (priv->chapter < book->chapter_max) {
        target_chapter = priv->chapter + 1;
    } else if (priv->book + 1 < (gint)priv->books->len) {
        target_book = priv->book + 1;
        target_chapter = 1;
    } else {
        return;
    }
    set_reference_internal(self, target_book, target_chapter, 1, FALSE);
    emit_navigation(self);
}

static void
on_prev_verse_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswordBookInfo *book;
    gint target_book = priv->book;
    gint target_chapter = priv->chapter;
    gint target_verse;

    (void)button;
    if (priv->books == NULL || priv->books->len == 0)
        return;
    if (priv->verse > 1) {
        target_verse = priv->verse - 1;
    } else if (priv->chapter > 1) {
        target_chapter = priv->chapter - 1;
        target_verse = get_verse_max(priv, target_chapter);
    } else if (priv->book > 0) {
        target_book = priv->book - 1;
        book = g_ptr_array_index(priv->books, target_book);
        target_chapter = book->chapter_max;
        target_verse = get_verse_max(priv, target_chapter);
    } else {
        return;
    }
    if (target_verse < 1)
        target_verse = 1;
    set_reference_internal(self, target_book, target_chapter,
                           target_verse, FALSE);
    emit_navigation(self);
}

static void
on_next_verse_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswordBookInfo *book;
    gint target_book = priv->book;
    gint target_chapter = priv->chapter;
    gint target_verse;
    gint verse_max = get_verse_max(priv, priv->chapter);

    (void)button;
    if (priv->books == NULL || priv->books->len == 0)
        return;
    if (priv->verse < verse_max) {
        target_verse = priv->verse + 1;
    } else {
        book = g_ptr_array_index(priv->books, priv->book);
        if (priv->chapter < book->chapter_max) {
            target_chapter = priv->chapter + 1;
        } else if (priv->book + 1 < (gint)priv->books->len) {
            target_book = priv->book + 1;
            target_chapter = 1;
        } else {
            return;
        }
        target_verse = 1;
    }
    set_reference_internal(self, target_book, target_chapter,
                           target_verse, FALSE);
    emit_navigation(self);
}

static gboolean
focus_filter_idle(gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    gtk_widget_grab_focus(GTK_WIDGET(priv->filter_entry));
    return G_SOURCE_REMOVE;
}

static void
schedule_filter_focus(GswordReferenceChooser *self)
{
    g_idle_add_full(G_PRIORITY_DEFAULT_IDLE, focus_filter_idle,
                    g_object_ref(self), g_object_unref);
}

static void
set_edit_mode(GswordReferenceChooser *self, gboolean editing)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    priv->editing = editing;
    if (priv->path_row == NULL)
        return;
    if (!editing) {
        gtk_popover_popdown(priv->popover);
        update_reference_text(priv, FALSE);
        gtk_widget_set_visible(priv->path_row, TRUE);
        gtk_widget_set_visible(priv->edit_row, FALSE);
        if (priv->edit_error != NULL) {
            gtk_label_set_text(priv->edit_error, "");
            gtk_widget_set_visible(GTK_WIDGET(priv->edit_error), FALSE);
        }
        update_navigation_labels(self);
        return;
    }
    update_reference_text(priv, FALSE);
    gtk_widget_set_visible(priv->path_row, FALSE);
    gtk_widget_set_visible(priv->edit_row, TRUE);
    if (priv->edit_error != NULL) {
        gtk_label_set_text(priv->edit_error, "");
        gtk_widget_set_visible(GTK_WIDGET(priv->edit_error), FALSE);
    }
    gtk_widget_grab_focus(GTK_WIDGET(priv->entry));
    gtk_editable_select_region(GTK_EDITABLE(priv->entry), 0, -1);
}

static void
on_apply_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    (void)button;
    on_entry_activate(priv->entry, self);
}

static void
on_edit_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    set_edit_mode(GSWORD_REFERENCE_CHOOSER(user_data), TRUE);
}

static void
on_cancel_clicked(GtkButton *button, gpointer user_data)
{
    (void)button;
    set_edit_mode(GSWORD_REFERENCE_CHOOSER(user_data), FALSE);
}

static gboolean
on_key_pressed(GtkEventControllerKey *controller, guint keyval,
               guint keycode, GdkModifierType state, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    (void)controller;
    (void)keycode;
    if ((state & GDK_CONTROL_MASK) != 0 &&
        (keyval == GDK_KEY_l || keyval == GDK_KEY_L)) {
        set_edit_mode(self, TRUE);
        return GDK_EVENT_STOP;
    }
    if (priv->editing && keyval == GDK_KEY_Escape) {
        set_edit_mode(self, FALSE);
        return GDK_EVENT_STOP;
    }
    return GDK_EVENT_PROPAGATE;
}

static void
update_from_text(GswordReferenceChooser *self, const gchar *text)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GError *error = NULL;
    GPtrArray *candidates = NULL;
    GswordReference reference;

    if (text == NULL || *text == '\0') {
        populate_book_list(priv, NULL);
        gtk_label_set_text(priv->hint,
                           _("Type a reference or choose a book."));
        return;
    }
    if (gsword_reference_parse_with_candidates(text, priv->locale,
                                                priv->v11n, &reference,
                                                &candidates, &error)) {
        priv->book = reference.book;
        priv->chapter = reference.chapter;
        priv->verse = reference.verse;
        priv->verse_end = reference.verse_end;
        populate_book_list(priv, candidates);
        populate_chapter_buttons(priv);
        populate_verse_buttons(priv);
        update_navigation_labels(self);
        gtk_label_set_text(priv->hint, "");
    } else if (g_error_matches(error, GSWORD_REFERENCE_ERROR,
                               GSWORD_REFERENCE_ERROR_AMBIGUOUS_BOOK) &&
               candidates != NULL && candidates->len > 0) {
        populate_book_list(priv, candidates);
        gtk_label_set_text(priv->hint,
                           _("Multiple books match; choose one."));
    } else {
        gtk_label_set_text(priv->hint,
                           error != NULL ? error->message
                                         : _("Cannot parse reference"));
    }
    g_clear_error(&error);
    g_clear_pointer(&candidates, g_ptr_array_unref);
    gsword_reference_clear(&reference);
}

static void
activate_text(GswordReferenceChooser *self, const gchar *text)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GError *error = NULL;
    GPtrArray *candidates = NULL;
    GswordReference reference;

    if (!gsword_reference_parse_with_candidates(text, priv->locale,
                                                priv->v11n, &reference,
                                                &candidates, &error)) {
        if (g_error_matches(error, GSWORD_REFERENCE_ERROR,
                            GSWORD_REFERENCE_ERROR_AMBIGUOUS_BOOK) &&
            candidates != NULL && candidates->len > 1) {
            populate_book_list(priv, candidates);
            populate_chapter_buttons(priv);
            populate_verse_buttons(priv);
            gtk_label_set_text(priv->hint,
                               _("Multiple books match; choose one."));
            priv->updating = TRUE;
            if (priv->filter_entry != NULL)
                gtk_editable_set_text(GTK_EDITABLE(priv->filter_entry),
                                      text);
            priv->updating = FALSE;
            set_edit_mode(self, FALSE);
            gtk_popover_popup(priv->popover);
            schedule_filter_focus(self);
        } else {
            const gchar *message = error != NULL
                                 ? error->message
                                 : _("Cannot parse reference");

            gtk_label_set_text(priv->hint, message);
            if (priv->edit_error != NULL) {
                gtk_label_set_text(priv->edit_error, message);
                gtk_widget_set_visible(GTK_WIDGET(priv->edit_error), TRUE);
            }
            gtk_widget_grab_focus(GTK_WIDGET(priv->entry));
        }
        g_clear_error(&error);
        g_clear_pointer(&candidates, g_ptr_array_unref);
        gsword_reference_clear(&reference);
        return;
    }
    g_clear_error(&error);
    g_clear_pointer(&candidates, g_ptr_array_unref);
    set_reference_range_internal(self, reference.book, reference.chapter,
                                 reference.verse, reference.verse_end,
                                 FALSE);
    gsword_reference_clear(&reference);
    gtk_label_set_text(priv->hint, "");
    g_signal_emit(self, signals[SIGNAL_CHANGED], 0);
    g_signal_emit(self, signals[SIGNAL_ACTIVATE], 0);
    set_edit_mode(self, FALSE);
}

static void
on_entry_activate(GtkEntry *entry, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);

    activate_text(self, gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static void
on_entry_changed(GtkEditable *editable, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    if (!priv->updating && priv->edit_error != NULL &&
        gtk_widget_get_visible(GTK_WIDGET(priv->edit_error))) {
        gtk_label_set_text(priv->edit_error, "");
        gtk_widget_set_visible(GTK_WIDGET(priv->edit_error), FALSE);
    }
    if (priv->updating || !gtk_widget_get_visible(GTK_WIDGET(priv->popover)))
        return;
    update_from_text(self, gtk_editable_get_text(editable));
}

static void
on_popover_filter_changed(GtkEditable *editable, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    if (priv->updating)
        return;
    update_from_text(self, gtk_editable_get_text(editable));
}

static void
on_popover_filter_activate(GtkEntry *entry, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);

    activate_text(self, gtk_editable_get_text(GTK_EDITABLE(entry)));
}

static void
on_button_clicked(GtkButton *button, gpointer user_data)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(user_data);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    (void)button;
    if (gtk_widget_get_visible(GTK_WIDGET(priv->popover))) {
        gtk_popover_popdown(priv->popover);
        return;
    }
    update_reference_text(priv, TRUE);
    refresh_picker(priv, TRUE);
    gtk_label_set_text(priv->hint,
                       _("Type a reference or choose a book."));
    gtk_popover_popup(priv->popover);
    schedule_filter_focus(self);
}

static void
load_books(GswordReferenceChooserPrivate *priv)
{
    gint count;
    gint i;
    gint ot_books = 0;

    g_clear_pointer(&priv->books, g_ptr_array_unref);
    priv->books = g_ptr_array_new_with_free_func(book_info_free);
    if (priv->v11n == NULL)
        return;
    count = gsw_versification_get_book_count(priv->v11n);
    gsw_versification_get_bmax(priv->v11n, &ot_books, NULL);
    for (i = 0; i < count; i++) {
        GswBook *book = gsw_versification_get_book(priv->v11n, i);
        GswordBookInfo *info;
        const gchar *name;
        const gchar *abbrev;

        if (book == NULL)
            continue;
        name = gsw_book_get_name_for_locale(book, priv->locale);
        abbrev = gsw_book_get_preferred_abbreviation_for_locale(book,
                                                                priv->locale);
        info = g_new0(GswordBookInfo, 1);
        info->index = i;
        info->testament = i < ot_books ? 1 : 2;
        info->chapter_max = gsw_book_get_chapter_max(book);
        info->osis = g_strdup(gsw_book_get_osis_name(book));
        info->name = g_strdup(name != NULL ? name : info->osis);
        info->abbrev = g_strdup(abbrev != NULL ? abbrev : "");
        g_ptr_array_add(priv->books, info);
    }
    if (priv->books->len == 0)
        return;
    if (priv->book < 0 || priv->book >= (gint)priv->books->len)
        priv->book = 0;
    if (priv->chapter < 1 ||
        priv->chapter > ((GswordBookInfo *)g_ptr_array_index(
            priv->books, priv->book))->chapter_max)
        priv->chapter = 1;
    if (priv->verse < 1)
        priv->verse = 1;
}

void
gsword_reference_chooser_set_versification(
    GswordReferenceChooser *self, const gchar *versification)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GswVersificationMgr *mgr = gsw_versification_mgr_get_default();
    GswVersification *v11n;

    if (versification == NULL || *versification == '\0')
        versification = "KJV";
    v11n = gsw_versification_mgr_get_system(mgr, versification);
    if (v11n == NULL)
        v11n = gsw_versification_mgr_get_system(mgr, "KJV");
    priv->v11n = v11n;
    g_free(priv->versification_name);
    priv->versification_name = g_strdup(versification);
    load_books(priv);
    if (priv->books != NULL && priv->books->len > 0)
        update_reference_text(priv, FALSE);
    refresh_visible_picker(priv, TRUE);
    update_navigation_labels(self);
}

void
gsword_reference_chooser_set_locale(GswordReferenceChooser *self,
                                    const gchar *locale)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    g_free(priv->locale);
    priv->locale = g_strdup(locale != NULL && *locale != '\0' ? locale : "en");
    load_books(priv);
    if (priv->books == NULL || priv->books->len == 0)
        return;
    update_reference_text(priv, FALSE);
    refresh_visible_picker(priv, TRUE);
    update_navigation_labels(self);
}

void
gsword_reference_chooser_set_reference(GswordReferenceChooser *self,
                                       gint book, gint chapter, gint verse)
{
    g_return_if_fail(GSWORD_IS_REFERENCE_CHOOSER(self));
    set_reference_internal(self, book, chapter, verse, FALSE);
}

void
gsword_reference_chooser_set_reference_range(GswordReferenceChooser *self,
                                             gint book, gint chapter,
                                             gint verse, gint verse_end)
{
    g_return_if_fail(GSWORD_IS_REFERENCE_CHOOSER(self));
    set_reference_range_internal(self, book, chapter, verse, verse_end,
                                 FALSE);
}

gboolean
gsword_reference_chooser_get_reference(GswordReferenceChooser *self,
                                       gint *book, gint *chapter, gint *verse)
{
    GswordReferenceChooserPrivate *priv;

    g_return_val_if_fail(GSWORD_IS_REFERENCE_CHOOSER(self), FALSE);
    priv = chooser_priv(self);
    if (book != NULL)
        *book = priv->book;
    if (chapter != NULL)
        *chapter = priv->chapter;
    if (verse != NULL)
        *verse = priv->verse;
    return priv->books != NULL && priv->books->len > 0;
}

gint
gsword_reference_chooser_get_verse_end(GswordReferenceChooser *self)
{
    g_return_val_if_fail(GSWORD_IS_REFERENCE_CHOOSER(self), 0);
    return chooser_priv(self)->verse_end;
}

gchar *
gsword_reference_chooser_dup_osis(GswordReferenceChooser *self)
{
    GswordReferenceChooserPrivate *priv;

    g_return_val_if_fail(GSWORD_IS_REFERENCE_CHOOSER(self), NULL);
    priv = chooser_priv(self);
    return g_strdup(book_osis(priv, priv->book));
}

void
gsword_reference_chooser_begin_edit(GswordReferenceChooser *self)
{
    g_return_if_fail(GSWORD_IS_REFERENCE_CHOOSER(self));
    set_edit_mode(self, TRUE);
}

static void
gsword_reference_chooser_dispose(GObject *object)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(object);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    if (priv->popover != NULL) {
        if (gtk_widget_get_parent(GTK_WIDGET(priv->popover)) != NULL)
            gtk_widget_unparent(GTK_WIDGET(priv->popover));
        priv->popover = NULL;
    }
    G_OBJECT_CLASS(gsword_reference_chooser_parent_class)->dispose(object);
}

static void
gsword_reference_chooser_finalize(GObject *object)
{
    GswordReferenceChooser *self = GSWORD_REFERENCE_CHOOSER(object);
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    g_clear_pointer(&priv->books, g_ptr_array_unref);
    g_free(priv->locale);
    g_free(priv->versification_name);
    G_OBJECT_CLASS(gsword_reference_chooser_parent_class)->finalize(object);
}

static void
gsword_reference_chooser_class_init(GswordReferenceChooserClass *klass)
{
    GObjectClass *object_class = G_OBJECT_CLASS(klass);

    object_class->dispose = gsword_reference_chooser_dispose;
    object_class->finalize = gsword_reference_chooser_finalize;
    signals[SIGNAL_CHANGED] = g_signal_new(
        "changed", G_OBJECT_CLASS_TYPE(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0);
    signals[SIGNAL_ACTIVATE] = g_signal_new(
        "activate", G_OBJECT_CLASS_TYPE(klass), G_SIGNAL_RUN_LAST,
        0, NULL, NULL, NULL, G_TYPE_NONE, 0);
}

static void
ensure_widget_css(void)
{
    static gsize initialized = 0;

    if (!g_once_init_enter(&initialized))
        return;
    {
        GdkDisplay *display = gdk_display_get_default();

        if (display != NULL) {
            GtkCssProvider *provider = gtk_css_provider_new();

            gtk_css_provider_load_from_string(provider,
                ".gsword-number-button { padding: 0; min-width: 0;"
                " min-height: 0; }\n"
                ".gsword-current-book { background-color:"
                " alpha(currentColor, 0.12); border-radius: 6px; }");
            gtk_style_context_add_provider_for_display(
                display, GTK_STYLE_PROVIDER(provider),
                GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
            g_object_unref(provider);
        }
    }
    g_once_init_leave(&initialized, 1);
}

static GtkButton *
make_path_segment_button(GtkLabel **label_out, gint width, gint width_chars)
{
    GtkButton *button = GTK_BUTTON(gtk_button_new());
    GtkLabel *label = GTK_LABEL(gtk_label_new(""));

    gtk_label_set_xalign(label, 0.5f);
    gtk_label_set_width_chars(label, width_chars);
    gtk_label_set_ellipsize(label, PANGO_ELLIPSIZE_END);
    gtk_button_set_child(button, GTK_WIDGET(label));
    gtk_widget_set_size_request(GTK_WIDGET(button), width,
                                GSWORD_PATH_HEIGHT);
    gtk_widget_set_hexpand(GTK_WIDGET(button), FALSE);
    gtk_widget_set_halign(GTK_WIDGET(button), GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(GTK_WIDGET(button), "flat");
    *label_out = label;
    return button;
}

static void
build_reference_path_row(GswordReferenceChooser *self)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GtkWidget *nav_row;
    GtkWidget *separator;
    GtkWidget *edit_button;

    priv->entry = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(priv->entry,
                                   "Gen 1:1 / 创 1:1 / 1 Cor 13");
    gtk_widget_set_hexpand(GTK_WIDGET(priv->entry), TRUE);
    gtk_entry_set_activates_default(priv->entry, FALSE);
    g_signal_connect(priv->entry, "activate",
                     G_CALLBACK(on_entry_activate), self);
    g_signal_connect(priv->entry, "changed",
                     G_CALLBACK(on_entry_changed), self);

    nav_row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);
    priv->prev_book_button = GTK_BUTTON(
        gtk_button_new_from_icon_name("go-previous-symbolic"));
    priv->next_book_button = GTK_BUTTON(
        gtk_button_new_from_icon_name("go-next-symbolic"));
    priv->prev_chapter_button = GTK_BUTTON(
        gtk_button_new_from_icon_name("go-previous-symbolic"));
    priv->next_chapter_button = GTK_BUTTON(
        gtk_button_new_from_icon_name("go-next-symbolic"));
    priv->prev_verse_button = GTK_BUTTON(
        gtk_button_new_from_icon_name("go-previous-symbolic"));
    priv->next_verse_button = GTK_BUTTON(
        gtk_button_new_from_icon_name("go-next-symbolic"));
    edit_button = gsword_ui_flat_icon_button(
        "document-edit-symbolic", _("Edit reference (Ctrl+L)"));
    g_signal_connect(edit_button, "clicked",
                     G_CALLBACK(on_edit_clicked), self);
    priv->edit_button = GTK_BUTTON(edit_button);
    priv->book_button = make_path_segment_button(
        &priv->book_label, GSWORD_PATH_BOOK_WIDTH, 12);
    priv->chapter_button = make_path_segment_button(
        &priv->chapter_label, GSWORD_PATH_CHAPTER_WIDTH, 3);
    priv->verse_button = make_path_segment_button(
        &priv->verse_label, GSWORD_PATH_VERSE_WIDTH, 2);
    priv->colon_label = GTK_LABEL(gtk_label_new(":"));
    gtk_widget_set_valign(GTK_WIDGET(priv->colon_label), GTK_ALIGN_CENTER);
    gtk_widget_add_css_class(GTK_WIDGET(priv->book_button), "flat");
    gtk_widget_add_css_class(GTK_WIDGET(priv->chapter_button), "flat");
    gtk_widget_add_css_class(GTK_WIDGET(priv->verse_button), "flat");
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->prev_book_button),
                                _("Previous book"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->next_book_button),
                                _("Next book"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->prev_chapter_button),
                                _("Previous chapter"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->next_chapter_button),
                                _("Next chapter"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->book_button),
                                _("Choose a book"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->chapter_button),
                                _("Choose a chapter"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->prev_verse_button),
                                _("Previous verse"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->next_verse_button),
                                _("Next verse"));
    gtk_widget_set_tooltip_text(GTK_WIDGET(priv->verse_button),
                                _("Choose a verse"));
    g_signal_connect(priv->prev_book_button, "clicked",
                     G_CALLBACK(on_prev_book_clicked), self);
    g_signal_connect(priv->next_book_button, "clicked",
                     G_CALLBACK(on_next_book_clicked), self);
    g_signal_connect(priv->prev_chapter_button, "clicked",
                     G_CALLBACK(on_prev_chapter_clicked), self);
    g_signal_connect(priv->next_chapter_button, "clicked",
                     G_CALLBACK(on_next_chapter_clicked), self);
    g_signal_connect(priv->prev_verse_button, "clicked",
                     G_CALLBACK(on_prev_verse_clicked), self);
    g_signal_connect(priv->next_verse_button, "clicked",
                     G_CALLBACK(on_next_verse_clicked), self);
    g_signal_connect(priv->book_button, "clicked",
                     G_CALLBACK(on_button_clicked), self);
    g_signal_connect(priv->chapter_button, "clicked",
                     G_CALLBACK(on_button_clicked), self);
    g_signal_connect(priv->verse_button, "clicked",
                     G_CALLBACK(on_button_clicked), self);
    separator = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_margin_start(GTK_WIDGET(priv->book_button), 4);
    gtk_widget_set_margin_end(GTK_WIDGET(priv->book_button), 4);
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->prev_book_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->book_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->next_book_button));
    gtk_box_append(GTK_BOX(nav_row), separator);
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->prev_chapter_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->chapter_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->next_chapter_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->colon_label));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->prev_verse_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->verse_button));
    gtk_box_append(GTK_BOX(nav_row), GTK_WIDGET(priv->next_verse_button));
    gtk_box_append(GTK_BOX(nav_row), edit_button);

    {
        GtkWidget *edit_box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 4);

        priv->apply_button = GTK_BUTTON(
            gtk_button_new_from_icon_name("object-select-symbolic"));
        priv->cancel_button = GTK_BUTTON(
            gtk_button_new_from_icon_name("window-close-symbolic"));
        gtk_widget_add_css_class(GTK_WIDGET(priv->apply_button), "flat");
        gtk_widget_add_css_class(GTK_WIDGET(priv->cancel_button), "flat");
        gtk_widget_set_tooltip_text(GTK_WIDGET(priv->apply_button),
                                    _("Apply reference"));
        gtk_widget_set_tooltip_text(GTK_WIDGET(priv->cancel_button),
                                    _("Cancel editing"));
        g_signal_connect(priv->apply_button, "clicked",
                         G_CALLBACK(on_apply_clicked), self);
        g_signal_connect(priv->cancel_button, "clicked",
                         G_CALLBACK(on_cancel_clicked), self);
        gtk_box_append(GTK_BOX(edit_box), GTK_WIDGET(priv->entry));
        gtk_box_append(GTK_BOX(edit_box), GTK_WIDGET(priv->apply_button));
        gtk_box_append(GTK_BOX(edit_box), GTK_WIDGET(priv->cancel_button));

        priv->edit_error = GTK_LABEL(gtk_label_new(""));
        gtk_label_set_xalign(priv->edit_error, 0.0f);
        gtk_label_set_wrap(priv->edit_error, TRUE);
        gtk_widget_add_css_class(GTK_WIDGET(priv->edit_error), "error");
        gtk_widget_add_css_class(GTK_WIDGET(priv->edit_error), "caption");
        gtk_widget_set_margin_start(GTK_WIDGET(priv->edit_error), 4);
        gtk_widget_set_margin_end(GTK_WIDGET(priv->edit_error), 4);
        gtk_widget_set_visible(GTK_WIDGET(priv->edit_error), FALSE);

        priv->path_row = nav_row;
        priv->edit_row = edit_box;
        gtk_widget_set_visible(edit_box, FALSE);
        gtk_widget_set_can_target(nav_row, TRUE);
        gtk_box_append(GTK_BOX(self), nav_row);
        gtk_box_append(GTK_BOX(self), edit_box);
        gtk_box_append(GTK_BOX(self), GTK_WIDGET(priv->edit_error));
    }

    {
        GtkEventController *key_controller = gtk_event_controller_key_new();

        g_signal_connect(key_controller, "key-pressed",
                         G_CALLBACK(on_key_pressed), self);
        gtk_event_controller_set_propagation_phase(
            key_controller, GTK_PHASE_CAPTURE);
        gtk_widget_add_controller(GTK_WIDGET(self), key_controller);
    }
}

static void
build_reference_picker(GswordReferenceChooser *self)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GtkWidget *chapter_scroll;
    GtkWidget *verse_scroll;
    GtkWidget *popover_box;
    GtkWidget *paned;
    GtkWidget *pane_separator;
    GtkWidget *book_page;
    GtkWidget *chapter_page;

    priv->filter_entry = GTK_ENTRY(gtk_entry_new());
    gtk_entry_set_placeholder_text(priv->filter_entry,
                                   _("Type to filter books / references"));
    g_signal_connect(priv->filter_entry, "changed",
                     G_CALLBACK(on_popover_filter_changed), self);
    g_signal_connect(priv->filter_entry, "activate",
                     G_CALLBACK(on_popover_filter_activate), self);

    priv->popover = GTK_POPOVER(gtk_popover_new());
    gtk_popover_set_autohide(priv->popover, TRUE);
    gtk_popover_set_has_arrow(priv->popover, TRUE);
    gtk_popover_set_position(priv->popover, GTK_POS_BOTTOM);
    gtk_widget_set_focusable(GTK_WIDGET(priv->popover), FALSE);
    gtk_widget_set_parent(GTK_WIDGET(priv->popover),
                          GTK_WIDGET(priv->chapter_button));

    paned = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
    book_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    chapter_page = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    pane_separator = gtk_separator_new(GTK_ORIENTATION_VERTICAL);
    gtk_widget_set_size_request(book_page, GSWORD_BOOK_PANE_WIDTH, -1);
    gtk_widget_set_hexpand(book_page, FALSE);
    gtk_widget_set_hexpand(chapter_page, TRUE);
    gtk_widget_set_margin_end(book_page, 4);
    gtk_widget_set_margin_start(chapter_page, 4);
    gtk_box_append(GTK_BOX(book_page),
                   gtk_label_new(_("Books")));
    gtk_box_append(GTK_BOX(chapter_page),
                   gtk_label_new(_("Chapters")));
    gtk_widget_add_css_class(gtk_widget_get_last_child(book_page),
                             "heading");
    gtk_widget_add_css_class(gtk_widget_get_last_child(chapter_page),
                             "heading");

    {
        GtkWidget *book_notebook = gtk_notebook_new();
        const gchar *tab_labels[2] = { _("Old Testament"), _("New Testament") };
        guint i;

        for (i = 0; i < 2; i++) {
            GtkWidget *book_scroll = gtk_scrolled_window_new();

            priv->book_lists[i] = GTK_LIST_BOX(gtk_list_box_new());
            gtk_list_box_set_selection_mode(priv->book_lists[i],
                                            GTK_SELECTION_NONE);
            gtk_list_box_set_activate_on_single_click(priv->book_lists[i],
                                                      TRUE);
            g_signal_connect(priv->book_lists[i], "row-activated",
                             G_CALLBACK(on_book_selected), self);
            {
                GtkEventController *key = gtk_event_controller_key_new();

                gtk_widget_set_focusable(GTK_WIDGET(priv->book_lists[i]), TRUE);
                g_signal_connect(key, "key-pressed",
                                 G_CALLBACK(on_book_list_key_pressed), self);
                gtk_event_controller_set_propagation_phase(
                    key, GTK_PHASE_CAPTURE);
                gtk_widget_add_controller(GTK_WIDGET(priv->book_lists[i]), key);
            }
            gtk_scrolled_window_set_child(
                GTK_SCROLLED_WINDOW(book_scroll),
                GTK_WIDGET(priv->book_lists[i]));
            gtk_widget_set_vexpand(book_scroll, TRUE);
            gtk_notebook_append_page(
                GTK_NOTEBOOK(book_notebook), book_scroll,
                gtk_label_new(tab_labels[i]));
        }
        gtk_widget_set_size_request(book_notebook,
                                    GSWORD_BOOK_NOTEBOOK_WIDTH,
                                    GSWORD_BOOK_NOTEBOOK_HEIGHT);
        gtk_widget_set_vexpand(book_notebook, TRUE);
        priv->book_notebook = GTK_NOTEBOOK(book_notebook);
        gtk_box_append(GTK_BOX(book_page), book_notebook);
    }

    priv->chapter_grid = GTK_GRID(gtk_grid_new());
    gtk_grid_set_column_spacing(priv->chapter_grid,
                                GSWORD_NUMBER_GRID_SPACING);
    gtk_grid_set_row_spacing(priv->chapter_grid,
                             GSWORD_NUMBER_GRID_SPACING);
    gtk_widget_set_halign(GTK_WIDGET(priv->chapter_grid), GTK_ALIGN_START);
    gtk_widget_set_valign(GTK_WIDGET(priv->chapter_grid), GTK_ALIGN_START);
    gtk_widget_set_size_request(
        GTK_WIDGET(priv->chapter_grid),
        GSWORD_NUMBER_GRID_WIDTH, GSWORD_NUMBER_GRID_HEIGHT);
    {
        GtkEventController *key = gtk_event_controller_key_new();

        g_signal_connect(key, "key-pressed",
                         G_CALLBACK(on_chapter_key_pressed), self);
        gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
        gtk_widget_add_controller(GTK_WIDGET(priv->chapter_grid), key);
    }
    chapter_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(chapter_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(chapter_scroll),
                                  GTK_WIDGET(priv->chapter_grid));
    gtk_widget_set_size_request(chapter_scroll,
                                GSWORD_NUMBER_SCROLL_WIDTH,
                                GSWORD_NUMBER_GRID_HEIGHT);
    gtk_widget_set_vexpand(chapter_scroll, FALSE);
    gtk_box_append(GTK_BOX(chapter_page), chapter_scroll);

    {
        GtkWidget *verse_label = gtk_label_new(_("Verses"));

        gtk_widget_add_css_class(verse_label, "heading");
        gtk_box_append(GTK_BOX(chapter_page), verse_label);
    }
    priv->verse_grid = GTK_GRID(gtk_grid_new());
    gtk_grid_set_column_spacing(priv->verse_grid,
                                GSWORD_NUMBER_GRID_SPACING);
    gtk_grid_set_row_spacing(priv->verse_grid,
                             GSWORD_NUMBER_GRID_SPACING);
    gtk_widget_set_halign(GTK_WIDGET(priv->verse_grid), GTK_ALIGN_START);
    gtk_widget_set_valign(GTK_WIDGET(priv->verse_grid), GTK_ALIGN_START);
    gtk_widget_set_size_request(
        GTK_WIDGET(priv->verse_grid),
        GSWORD_NUMBER_GRID_WIDTH, GSWORD_NUMBER_GRID_HEIGHT);
    {
        GtkEventController *key = gtk_event_controller_key_new();

        g_signal_connect(key, "key-pressed",
                         G_CALLBACK(on_verse_key_pressed), self);
        gtk_event_controller_set_propagation_phase(key, GTK_PHASE_CAPTURE);
        gtk_widget_add_controller(GTK_WIDGET(priv->verse_grid), key);
    }
    verse_scroll = gtk_scrolled_window_new();
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(verse_scroll),
                                   GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(verse_scroll),
                                  GTK_WIDGET(priv->verse_grid));
    gtk_widget_set_size_request(verse_scroll,
                                GSWORD_NUMBER_SCROLL_WIDTH,
                                GSWORD_NUMBER_GRID_HEIGHT);
    gtk_box_append(GTK_BOX(chapter_page), verse_scroll);

    gtk_box_append(GTK_BOX(paned), book_page);
    gtk_box_append(GTK_BOX(paned), pane_separator);
    gtk_box_append(GTK_BOX(paned), chapter_page);

    priv->hint = GTK_LABEL(gtk_label_new(
        _("Type a reference or choose a book.")));
    gtk_label_set_xalign(priv->hint, 0.0f);
    gtk_label_set_wrap(priv->hint, TRUE);
    gtk_widget_add_css_class(GTK_WIDGET(priv->hint), "dim-label");
    gtk_widget_set_margin_start(GTK_WIDGET(priv->hint), 8);
    gtk_widget_set_margin_end(GTK_WIDGET(priv->hint), 8);
    gtk_widget_set_margin_top(GTK_WIDGET(priv->hint), 6);
    gtk_widget_set_margin_bottom(GTK_WIDGET(priv->hint), 6);

    popover_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_margin_start(GTK_WIDGET(priv->filter_entry),
                                GSWORD_POPOVER_MARGIN);
    gtk_widget_set_margin_end(GTK_WIDGET(priv->filter_entry),
                              GSWORD_POPOVER_MARGIN);
    gtk_widget_set_margin_top(GTK_WIDGET(priv->filter_entry),
                              GSWORD_POPOVER_MARGIN);
    gtk_widget_set_margin_bottom(GTK_WIDGET(priv->filter_entry),
                                 GSWORD_POPOVER_MARGIN);
    gtk_box_append(GTK_BOX(popover_box), GTK_WIDGET(priv->filter_entry));
    gtk_box_append(GTK_BOX(popover_box), paned);
    gtk_box_append(GTK_BOX(popover_box), GTK_WIDGET(priv->hint));
    gtk_popover_set_child(priv->popover, popover_box);
}

static void
gsword_reference_chooser_init(GswordReferenceChooser *self)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);

    gtk_orientable_set_orientation(GTK_ORIENTABLE(self),
                                   GTK_ORIENTATION_VERTICAL);
    gtk_box_set_spacing(GTK_BOX(self), 4);

    priv->self = self;
    priv->v11n = gsw_versification_mgr_get_system(
        gsw_versification_mgr_get_default(), "KJV");
    priv->versification_name = g_strdup("KJV");
    priv->locale = g_strdup("en");
    priv->book = 0;
    priv->chapter = 1;
    priv->verse = 1;

    ensure_widget_css();
    build_reference_path_row(self);
    build_reference_picker(self);

    load_books(priv);
    refresh_picker(priv, TRUE);
    update_navigation_labels(self);
    if (priv->books != NULL && priv->books->len > 0)
        update_reference_text(priv, FALSE);
}

static void
set_compact_internal(GswordReferenceChooser *self, gboolean compact)
{
    GswordReferenceChooserPrivate *priv = chooser_priv(self);
    GtkWidget *child;

    priv->compact = compact;
    if (priv->path_row != NULL) {
        child = gtk_widget_get_first_child(priv->path_row);
        while (child != NULL) {
            gboolean keep = child == GTK_WIDGET(priv->book_button) ||
                            child == GTK_WIDGET(priv->chapter_button) ||
                            child == GTK_WIDGET(priv->colon_label) ||
                            child == GTK_WIDGET(priv->verse_button) ||
                            child == GTK_WIDGET(priv->edit_button);

            gtk_widget_set_visible(child, compact ? keep : TRUE);
            child = gtk_widget_get_next_sibling(child);
        }
    }
    update_navigation_labels(self);
}

static GtkWidget *
new_chooser(const gchar *versification, const gchar *locale,
            gboolean compact)
{
    GswordReferenceChooser *self = g_object_new(
        GSWORD_TYPE_REFERENCE_CHOOSER, NULL);

    if (versification != NULL && *versification != '\0')
        gsword_reference_chooser_set_versification(self, versification);
    if (locale != NULL && *locale != '\0')
        gsword_reference_chooser_set_locale(self, locale);
    if (compact)
        set_compact_internal(self, TRUE);
    return GTK_WIDGET(self);
}

GtkWidget *
gsword_reference_chooser_new(const gchar *versification,
                             const gchar *locale)
{
    return new_chooser(versification, locale, FALSE);
}

GtkWidget *
gsword_reference_chooser_new_compact(const gchar *versification,
                                     const gchar *locale)
{
    return new_chooser(versification, locale, TRUE);
}
