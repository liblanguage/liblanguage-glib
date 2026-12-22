/* editor.c - a small GTK4 text editor with grammar checking.
 *
 * The editor uses the Llg GObject binding (liblanguage-glib) to run
 * checks in a worker thread, underlines the matches and offers the
 * suggestions in a side panel, a tooltip and a context popover.
 */

#include <gtk/gtk.h>
#include <llg/llg.h>

#define ERROR_TAG_NAME "grammar-error"

typedef struct
{
  gint from;   /* character offsets in the GtkTextBuffer */
  gint to;
  guint match_index;
} ErrorRange;

#define NO_LANGUAGES_MESSAGE "No language data found; use --data-root"

typedef struct
{
  GtkWidget *window;
  GtkWidget *text_view;
  GtkWidget *language_dropdown;
  GtkWidget *check_switch;
  GtkWidget *spinner;
  GtkWidget *status_label;
  GtkWidget *errors_label;
  GtkWidget *matches_list;
  GtkWidget *popover;
  GtkWidget *popover_box;
  GtkTextBuffer *buffer;
  GtkTextTag *error_tag;
  LlgEngine *engine;

  GPtrArray *matches;       /* LlgMatch, owned */
  GArray *ranges;           /* ErrorRange */
  GPtrArray *languages;     /* LlgLanguage, owned */
  char **codes;             /* language codes, parallel to the dropdown */
  char *data_root;
  char *filename;
  char *current_language;

  GCancellable *check_cancellable;
  guint check_serial;
  guint debounce_id;
  gboolean loading_language;
} Editor;

typedef struct
{
  Editor *editor;
  guint serial;
} CheckRequest;

typedef struct
{
  Editor *editor;
  char *lang_code;
} LoadRequest;

typedef struct
{
  Editor *editor;
  gint from;
  gint to;
  char *replacement;
} SuggestionData;

/* ------------------------------------------------------------------------- */
/* Small helpers                                                             */
/* ------------------------------------------------------------------------- */

static char *
base_language_code (const char *code)
{
  const char *dash = strchr (code, '-');

  return dash != NULL ? g_strndup (code, dash - code) : g_strdup (code);
}

/* Regional variants share the data of the base language. */
static char *
language_data_dir (Editor *editor, const char *code)
{
  g_autofree char *base = base_language_code (code);

  if (editor->data_root == NULL)
    return NULL;

  return g_build_filename (editor->data_root, base, NULL);
}

static char *
buffer_text (Editor *editor)
{
  GtkTextIter start, end;

  gtk_text_buffer_get_bounds (editor->buffer, &start, &end);
  return gtk_text_buffer_get_text (editor->buffer, &start, &end, FALSE);
}

static gint
byte_to_char_offset (const char *text, gsize byte_offset)
{
  gsize length = strlen (text);

  if (byte_offset > length)
    byte_offset = length;

  return (gint) g_utf8_pointer_to_offset (text, text + byte_offset);
}

static ErrorRange *
range_at_offset (Editor *editor, gint offset)
{
  for (guint i = 0; i < editor->ranges->len; i++)
    {
      ErrorRange *range = &g_array_index (editor->ranges, ErrorRange, i);

      if (offset >= range->from && offset < range->to)
        return range;
    }

  return NULL;
}

static void
set_status (Editor *editor, const char *message)
{
  gtk_label_set_text (GTK_LABEL (editor->status_label),
                      message != NULL ? message : "");
}

static void
update_title (Editor *editor)
{
  g_autofree char *base = NULL;
  g_autofree char *title = NULL;
  gboolean modified = gtk_text_buffer_get_modified (editor->buffer);

  if (editor->filename != NULL)
    base = g_filename_display_basename (editor->filename);
  else
    base = g_strdup ("Untitled");

  title = g_strdup_printf ("%s%s - Grammar Editor", base, modified ? "*" : "");
  gtk_window_set_title (GTK_WINDOW (editor->window), title);
}

static void
update_issue_count (Editor *editor)
{
  guint count = editor->ranges != NULL ? editor->ranges->len : 0;
  g_autofree char *label = g_strdup_printf ("%u issue%s", count,
                                            count == 1 ? "" : "s");

  gtk_label_set_text (GTK_LABEL (editor->errors_label), label);
}

static void
show_error_dialog (Editor *editor, const char *message)
{
  GtkAlertDialog *dialog = gtk_alert_dialog_new ("%s", message);

  gtk_alert_dialog_show (dialog, GTK_WINDOW (editor->window));
  g_object_unref (dialog);
}

/* ------------------------------------------------------------------------- */
/* Applying and clearing matches                                             */
/* ------------------------------------------------------------------------- */

static void
clear_marks (Editor *editor)
{
  GtkTextIter start, end;

  gtk_text_buffer_get_bounds (editor->buffer, &start, &end);
  gtk_text_buffer_remove_tag (editor->buffer, editor->error_tag, &start, &end);

  g_clear_pointer (&editor->matches, g_ptr_array_unref);
  g_array_set_size (editor->ranges, 0);
  gtk_list_box_remove_all (GTK_LIST_BOX (editor->matches_list));
  update_issue_count (editor);
}

static void
on_suggestion_clicked (GtkButton *button, SuggestionData *data)
{
  /* Applying the suggestion changes the buffer, which clears the issue
   * rows and may destroy this button and its closure data. Copy what is
   * needed before touching the buffer. */
  Editor *editor = data->editor;
  gint from = data->from;
  gint to = data->to;
  g_autofree char *replacement = g_strdup (data->replacement);
  GtkTextIter start, end;

  gtk_text_buffer_get_iter_at_offset (editor->buffer, &start, from);
  gtk_text_buffer_get_iter_at_offset (editor->buffer, &end, to);

  gtk_text_buffer_begin_user_action (editor->buffer);
  gtk_text_buffer_delete (editor->buffer, &start, &end);
  gtk_text_buffer_insert (editor->buffer, &start, replacement, -1);
  gtk_text_buffer_end_user_action (editor->buffer);

  if (gtk_widget_get_visible (editor->popover))
    gtk_popover_popdown (GTK_POPOVER (editor->popover));
  gtk_widget_grab_focus (editor->text_view);
}

static void
suggestion_data_free (gpointer user_data, GClosure *closure)
{
  SuggestionData *data = user_data;

  g_free (data->replacement);
  g_free (data);
}

static GtkWidget *
suggestion_button_new (Editor *editor,
                       gint from,
                       gint to,
                       const char *replacement)
{
  GtkWidget *button = gtk_button_new_with_label (replacement);
  SuggestionData *data = g_new0 (SuggestionData, 1);

  gtk_widget_add_css_class (button, "flat");
  gtk_widget_set_halign (button, GTK_ALIGN_START);

  data->editor = editor;
  data->from = from;
  data->to = to;
  data->replacement = g_strdup (replacement);

  g_signal_connect_data (button, "clicked", G_CALLBACK (on_suggestion_clicked),
                         data, suggestion_data_free, 0);

  return button;
}

static void
on_match_row_activated (GtkListBox *box, GtkListBoxRow *row, Editor *editor)
{
  ErrorRange *range = g_object_get_data (G_OBJECT (row), "error-range");
  GtkTextIter start, end;

  if (range == NULL)
    return;

  gtk_text_buffer_get_iter_at_offset (editor->buffer, &start, range->from);
  gtk_text_buffer_get_iter_at_offset (editor->buffer, &end, range->to);
  gtk_text_buffer_select_range (editor->buffer, &start, &end);
  gtk_widget_grab_focus (editor->text_view);
}

static void
add_match_row (Editor *editor, LlgMatch *match, const ErrorRange *range)
{
  GtkWidget *row = gtk_list_box_row_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  GtkWidget *title = gtk_label_new (NULL);
  GtkWidget *message = gtk_label_new (llg_match_get_message (match));
  g_autofree char *markup = g_markup_printf_escaped ("<b>%s</b>",
                                                   llg_match_get_rule_id (match));
  ErrorRange *range_copy = g_new (ErrorRange, 1);
  const char *const *suggestions = llg_match_get_suggestions (match);
  guint suggestion_count = llg_match_get_suggestion_count (match);

  *range_copy = *range;
  g_object_set_data_full (G_OBJECT (row), "error-range", range_copy, g_free);

  gtk_label_set_markup (GTK_LABEL (title), markup);
  gtk_label_set_xalign (GTK_LABEL (title), 0.0f);
  gtk_label_set_xalign (GTK_LABEL (message), 0.0f);
  gtk_label_set_wrap (GTK_LABEL (message), TRUE);
  gtk_label_set_wrap_mode (GTK_LABEL (message), PANGO_WRAP_WORD_CHAR);
  gtk_widget_add_css_class (message, "dim-label");

  gtk_box_append (GTK_BOX (box), title);
  gtk_box_append (GTK_BOX (box), message);

  if (suggestion_count > 0)
    {
      GtkWidget *suggestions_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 4);

      for (guint i = 0; i < suggestion_count && i < 4; i++)
        gtk_box_append (GTK_BOX (suggestions_box),
                        suggestion_button_new (editor, range->from, range->to,
                                               suggestions[i]));

      gtk_box_append (GTK_BOX (box), suggestions_box);
    }

  gtk_widget_set_margin_start (box, 10);
  gtk_widget_set_margin_end (box, 10);
  gtk_widget_set_margin_top (box, 8);
  gtk_widget_set_margin_bottom (box, 8);

  gtk_list_box_row_set_child (GTK_LIST_BOX_ROW (row), box);
  gtk_list_box_append (GTK_LIST_BOX (editor->matches_list), row);
}

static void
apply_matches (Editor *editor, GPtrArray *matches)
{
  g_autofree char *text = buffer_text (editor);
  GtkTextIter start, end;

  clear_marks (editor);
  editor->matches = g_ptr_array_ref (matches);

  for (guint i = 0; i < matches->len; i++)
    {
      LlgMatch *match = g_ptr_array_index (matches, i);
      ErrorRange range;

      range.from = byte_to_char_offset (text, llg_match_get_from (match));
      range.to = byte_to_char_offset (text, llg_match_get_to (match));
      range.match_index = i;

      if (range.to <= range.from)
        continue;

      gtk_text_buffer_get_iter_at_offset (editor->buffer, &start, range.from);
      gtk_text_buffer_get_iter_at_offset (editor->buffer, &end, range.to);
      gtk_text_buffer_apply_tag (editor->buffer, editor->error_tag, &start, &end);

      g_array_append_val (editor->ranges, range);
      add_match_row (editor, match, &range);
    }

  update_issue_count (editor);
}

/* ------------------------------------------------------------------------- */
/* Checking                                                                  */
/* ------------------------------------------------------------------------- */

static void
on_check_finished (GObject *source, GAsyncResult *result, gpointer user_data)
{
  CheckRequest *request = user_data;
  Editor *editor = request->editor;
  g_autoptr(GError) error = NULL;
  g_autoptr(GPtrArray) matches = NULL;
  gboolean current = request->serial == editor->check_serial;

  matches = llg_engine_check_finish (LLG_ENGINE (source), result, &error);
  g_free (request);

  if (!current)
    return;

  gtk_spinner_stop (GTK_SPINNER (editor->spinner));
  g_clear_object (&editor->check_cancellable);

  if (matches == NULL)
    {
      if (!g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        set_status (editor, error->message);
      return;
    }

  apply_matches (editor, matches);
  set_status (editor, "Checked");
}

static void
start_check (Editor *editor)
{
  CheckRequest *request;
  g_autofree char *text = NULL;

  if (editor->current_language == NULL)
    {
      set_status (editor, NO_LANGUAGES_MESSAGE);
      return;
    }

  if (editor->loading_language ||
      !gtk_switch_get_active (GTK_SWITCH (editor->check_switch)))
    return;

  if (editor->check_cancellable != NULL)
    {
      g_cancellable_cancel (editor->check_cancellable);
      g_clear_object (&editor->check_cancellable);
    }

  editor->check_serial++;
  editor->check_cancellable = g_cancellable_new ();
  text = buffer_text (editor);

  request = g_new0 (CheckRequest, 1);
  request->editor = editor;
  request->serial = editor->check_serial;

  gtk_spinner_start (GTK_SPINNER (editor->spinner));
  set_status (editor, "Checking…");

  llg_engine_check_async (editor->engine, editor->current_language, text,
                          editor->check_cancellable, on_check_finished, request);
}

static gboolean
debounce_check_cb (gpointer user_data)
{
  Editor *editor = user_data;

  editor->debounce_id = 0;
  start_check (editor);
  return G_SOURCE_REMOVE;
}

static void
schedule_check (Editor *editor)
{
  if (editor->debounce_id != 0)
    g_source_remove (editor->debounce_id);

  editor->debounce_id = g_timeout_add (350, debounce_check_cb, editor);
}

static void
on_buffer_changed (GtkTextBuffer *buffer, Editor *editor)
{
  /* Invalidate in-flight checks: their results no longer match the text. */
  editor->check_serial++;

  if (editor->check_cancellable != NULL)
    {
      g_cancellable_cancel (editor->check_cancellable);
      g_clear_object (&editor->check_cancellable);
    }

  gtk_spinner_stop (GTK_SPINNER (editor->spinner));
  clear_marks (editor);
  schedule_check (editor);
}

static void
on_modified_changed (GtkTextBuffer *buffer, Editor *editor)
{
  update_title (editor);
}

static void
on_check_toggled (GtkSwitch *check, GParamSpec *pspec, Editor *editor)
{
  if (gtk_switch_get_active (check))
    {
      start_check (editor);
      return;
    }

  editor->check_serial++;
  if (editor->check_cancellable != NULL)
    {
      g_cancellable_cancel (editor->check_cancellable);
      g_clear_object (&editor->check_cancellable);
    }

  gtk_spinner_stop (GTK_SPINNER (editor->spinner));
  clear_marks (editor);
  set_status (editor, "Checking disabled");
}

/* ------------------------------------------------------------------------- */
/* Language loading                                                          */
/* ------------------------------------------------------------------------- */

static void
on_language_loaded (GObject *source, GAsyncResult *result, gpointer user_data)
{
  LoadRequest *request = user_data;
  Editor *editor = request->editor;
  g_autoptr(GError) error = NULL;
  gboolean ok = llg_engine_load_language_finish (LLG_ENGINE (source), result, &error);
  gboolean current = editor->current_language != NULL &&
                     g_strcmp0 (request->lang_code, editor->current_language) == 0;

  editor->loading_language = FALSE;
  gtk_spinner_stop (GTK_SPINNER (editor->spinner));
  gtk_widget_set_sensitive (editor->language_dropdown, TRUE);

  if (!ok)
    set_status (editor, error->message);
  else if (current)
    {
      set_status (editor, "Language loaded");
      start_check (editor);
    }

  g_free (request->lang_code);
  g_free (request);
}

static void
load_language (Editor *editor, const char *lang_code)
{
  LoadRequest *request;
  g_autofree char *data_dir = language_data_dir (editor, lang_code);

  editor->loading_language = TRUE;
  gtk_widget_set_sensitive (editor->language_dropdown, FALSE);
  gtk_spinner_start (GTK_SPINNER (editor->spinner));
  set_status (editor, "Loading language…");

  request = g_new0 (LoadRequest, 1);
  request->editor = editor;
  request->lang_code = g_strdup (lang_code);

  llg_engine_load_language_async (editor->engine, lang_code, data_dir, NULL,
                                  on_language_loaded, request);
}

static void
on_language_changed (GtkDropDown *dropdown, GParamSpec *pspec, Editor *editor)
{
  guint index = gtk_drop_down_get_selected (dropdown);

  if (index == GTK_INVALID_LIST_POSITION || editor->codes[index] == NULL)
    {
      set_status (editor, NO_LANGUAGES_MESSAGE);
      return;
    }

  /* Invalidate any in-flight check for the previous language. */
  editor->check_serial++;
  if (editor->check_cancellable != NULL)
    {
      g_cancellable_cancel (editor->check_cancellable);
      g_clear_object (&editor->check_cancellable);
    }
  gtk_spinner_stop (GTK_SPINNER (editor->spinner));

  g_free (editor->current_language);
  editor->current_language = g_strdup (editor->codes[index]);

  if (llg_engine_is_language_loaded (editor->engine, editor->current_language))
    start_check (editor);
  else
    load_language (editor, editor->current_language);
}

/* ------------------------------------------------------------------------- */
/* Popover and tooltip                                                       */
/* ------------------------------------------------------------------------- */

static void
clear_box (GtkWidget *box)
{
  GtkWidget *child;

  while ((child = gtk_widget_get_first_child (box)) != NULL)
    gtk_box_remove (GTK_BOX (box), child);
}

static void
show_suggestions_popover (Editor *editor, ErrorRange *range, GtkTextIter *iter)
{
  LlgMatch *match = g_ptr_array_index (editor->matches, range->match_index);
  const char *const *suggestions = llg_match_get_suggestions (match);
  guint suggestion_count = llg_match_get_suggestion_count (match);
  GdkRectangle rect;
  GtkWidget *label;

  clear_box (editor->popover_box);

  label = gtk_label_new (llg_match_get_message (match));
  gtk_label_set_wrap (GTK_LABEL (label), TRUE);
  gtk_label_set_xalign (GTK_LABEL (label), 0.0f);
  gtk_label_set_max_width_chars (GTK_LABEL (label), 40);
  gtk_box_append (GTK_BOX (editor->popover_box), label);

  if (suggestion_count == 0)
    {
      label = gtk_label_new ("No suggestions");
      gtk_widget_add_css_class (label, "dim-label");
      gtk_box_append (GTK_BOX (editor->popover_box), label);
    }
  else
    {
      for (guint i = 0; i < suggestion_count; i++)
        gtk_box_append (GTK_BOX (editor->popover_box),
                        suggestion_button_new (editor, range->from, range->to,
                                               suggestions[i]));
    }

  gtk_text_view_get_iter_location (GTK_TEXT_VIEW (editor->text_view), iter, &rect);
  gtk_text_view_buffer_to_window_coords (GTK_TEXT_VIEW (editor->text_view),
                                        GTK_TEXT_WINDOW_WIDGET,
                                        rect.x, rect.y, &rect.x, &rect.y);
  gtk_popover_set_pointing_to (GTK_POPOVER (editor->popover), &rect);
  gtk_popover_popup (GTK_POPOVER (editor->popover));
}

static void
on_text_view_right_click (GtkGestureClick *gesture,
                          int n_press,
                          double x,
                          double y,
                          Editor *editor)
{
  GtkTextIter iter;
  ErrorRange *range;
  int bx, by;

  gtk_text_view_window_to_buffer_coords (GTK_TEXT_VIEW (editor->text_view),
                                        GTK_TEXT_WINDOW_WIDGET,
                                        (int) x, (int) y, &bx, &by);
  gtk_text_view_get_iter_at_location (GTK_TEXT_VIEW (editor->text_view), &iter, bx, by);

  range = range_at_offset (editor, gtk_text_iter_get_offset (&iter));
  if (range != NULL)
    show_suggestions_popover (editor, range, &iter);
}

static gboolean
on_text_view_query_tooltip (GtkWidget *widget,
                            gint x,
                            gint y,
                            gboolean keyboard_mode,
                            GtkTooltip *tooltip,
                            Editor *editor)
{
  GtkTextIter iter;
  ErrorRange *range;
  LlgMatch *match;
  GString *text;
  int bx, by;

  if (keyboard_mode)
    return FALSE;

  gtk_text_view_window_to_buffer_coords (GTK_TEXT_VIEW (widget),
                                        GTK_TEXT_WINDOW_WIDGET,
                                        x, y, &bx, &by);
  gtk_text_view_get_iter_at_location (GTK_TEXT_VIEW (widget), &iter, bx, by);

  range = range_at_offset (editor, gtk_text_iter_get_offset (&iter));
  if (range == NULL)
    return FALSE;

  match = g_ptr_array_index (editor->matches, range->match_index);
  text = g_string_new (llg_match_get_message (match));

  if (llg_match_get_suggestion_count (match) > 0)
    {
      const char *const *suggestions = llg_match_get_suggestions (match);
      guint count = llg_match_get_suggestion_count (match);

      g_string_append (text, "\n\n");
      for (guint i = 0; i < count && i < 5; i++)
        {
          if (i > 0)
            g_string_append (text, ", ");
          g_string_append (text, suggestions[i]);
        }
    }

  gtk_tooltip_set_text (tooltip, text->str);
  g_string_free (text, TRUE);
  return TRUE;
}

/* ------------------------------------------------------------------------- */
/* Files                                                                     */
/* ------------------------------------------------------------------------- */

static void
save_to_path (Editor *editor, const char *path)
{
  g_autofree char *text = buffer_text (editor);
  g_autoptr(GError) error = NULL;

  if (!g_file_set_contents (path, text, -1, &error))
    {
      show_error_dialog (editor, error->message);
      return;
    }

  gtk_text_buffer_set_modified (editor->buffer, FALSE);
  update_title (editor);
  set_status (editor, "Saved");
}

static void
editor_load_file (Editor *editor, GFile *file)
{
  g_autofree char *contents = NULL;
  g_autoptr(GError) error = NULL;
  gsize length = 0;

  if (!g_file_load_contents (file, NULL, &contents, &length, NULL, &error))
    {
      show_error_dialog (editor, error->message);
      return;
    }

  if (!g_utf8_validate (contents, length, NULL))
    {
      show_error_dialog (editor, "The file is not valid UTF-8.");
      return;
    }

  gtk_text_buffer_set_text (editor->buffer, contents, (int) length);
  g_free (editor->filename);
  editor->filename = g_file_get_path (file);
  update_title (editor);
  set_status (editor, "Opened");
}

static void
on_open_dialog (GObject *source, GAsyncResult *result, gpointer user_data)
{
  GtkFileDialog *dialog = GTK_FILE_DIALOG (source);
  Editor *editor = user_data;
  g_autoptr(GError) error = NULL;
  GFile *file = gtk_file_dialog_open_finish (dialog, result, &error);

  if (file == NULL)
    {
      if (!g_error_matches (error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED) &&
          !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        show_error_dialog (editor, error->message);
      return;
    }

  editor_load_file (editor, file);
  g_object_unref (file);
}

static void
open_file_dialog (Editor *editor)
{
  GtkFileDialog *dialog = gtk_file_dialog_new ();
  GtkFileFilter *filter = gtk_file_filter_new ();
  GListStore *filters = g_list_store_new (GTK_TYPE_FILE_FILTER);

  gtk_file_dialog_set_title (dialog, "Open Text File");

  gtk_file_filter_set_name (filter, "Text files");
  gtk_file_filter_add_mime_type (filter, "text/plain");
  gtk_file_filter_add_pattern (filter, "*.txt");
  gtk_file_filter_add_pattern (filter, "*.md");
  g_list_store_append (filters, filter);
  gtk_file_dialog_set_filters (dialog, G_LIST_MODEL (filters));
  gtk_file_dialog_set_default_filter (dialog, filter);

  gtk_file_dialog_open (dialog, GTK_WINDOW (editor->window), NULL,
                        on_open_dialog, editor);

  g_object_unref (filters);
  g_object_unref (filter);
  g_object_unref (dialog);
}

static void
on_save_dialog (GObject *source, GAsyncResult *result, gpointer user_data)
{
  GtkFileDialog *dialog = GTK_FILE_DIALOG (source);
  Editor *editor = user_data;
  g_autoptr(GError) error = NULL;
  GFile *file = gtk_file_dialog_save_finish (dialog, result, &error);

  if (file == NULL)
    {
      if (!g_error_matches (error, GTK_DIALOG_ERROR, GTK_DIALOG_ERROR_DISMISSED) &&
          !g_error_matches (error, G_IO_ERROR, G_IO_ERROR_CANCELLED))
        show_error_dialog (editor, error->message);
      return;
    }

  g_free (editor->filename);
  editor->filename = g_file_get_path (file);
  g_object_unref (file);

  if (editor->filename != NULL)
    save_to_path (editor, editor->filename);

  update_title (editor);
}

static void
save_file_dialog (Editor *editor)
{
  GtkFileDialog *dialog;

  if (editor->filename != NULL)
    {
      save_to_path (editor, editor->filename);
      return;
    }

  dialog = gtk_file_dialog_new ();
  gtk_file_dialog_set_title (dialog, "Save Text File");
  gtk_file_dialog_set_initial_name (dialog, "document.txt");
  gtk_file_dialog_save (dialog, GTK_WINDOW (editor->window), NULL,
                        on_save_dialog, editor);
  g_object_unref (dialog);
}

static void
on_open_clicked (GtkButton *button, Editor *editor)
{
  open_file_dialog (editor);
}

static void
on_save_clicked (GtkButton *button, Editor *editor)
{
  save_file_dialog (editor);
}

/* ------------------------------------------------------------------------- */
/* UI construction                                                           */
/* ------------------------------------------------------------------------- */

static GtkWidget *
create_text_view (Editor *editor)
{
  GtkWidget *scrolled = gtk_scrolled_window_new ();
  GtkWidget *view = gtk_text_view_new ();
  GtkTextBuffer *buffer = gtk_text_view_get_buffer (GTK_TEXT_VIEW (view));
  GtkTextTag *tag = gtk_text_buffer_create_tag (buffer, ERROR_TAG_NAME, NULL);
  GtkGesture *gesture;
  GdkRGBA color;

  gtk_text_view_set_wrap_mode (GTK_TEXT_VIEW (view), GTK_WRAP_WORD);
  gtk_text_view_set_left_margin (GTK_TEXT_VIEW (view), 8);
  gtk_text_view_set_right_margin (GTK_TEXT_VIEW (view), 8);
  gtk_text_view_set_top_margin (GTK_TEXT_VIEW (view), 8);
  gtk_text_view_set_bottom_margin (GTK_TEXT_VIEW (view), 8);

  gdk_rgba_parse (&color, "#e01b24");
  g_object_set (tag,
                "underline", PANGO_UNDERLINE_ERROR,
                "underline-rgba", &color,
                NULL);

  gtk_widget_set_has_tooltip (view, TRUE);
  g_signal_connect (view, "query-tooltip",
                    G_CALLBACK (on_text_view_query_tooltip), editor);

  gesture = gtk_gesture_click_new ();
  gtk_gesture_single_set_button (GTK_GESTURE_SINGLE (gesture), GDK_BUTTON_SECONDARY);
  g_signal_connect (gesture, "pressed",
                    G_CALLBACK (on_text_view_right_click), editor);
  gtk_widget_add_controller (view, GTK_EVENT_CONTROLLER (gesture));

  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), view);

  editor->text_view = view;
  editor->buffer = buffer;
  editor->error_tag = tag;

  g_signal_connect (buffer, "changed", G_CALLBACK (on_buffer_changed), editor);
  g_signal_connect (buffer, "modified-changed",
                    G_CALLBACK (on_modified_changed), editor);

  return scrolled;
}

static GtkWidget *
create_matches_panel (Editor *editor)
{
  GtkWidget *scrolled = gtk_scrolled_window_new ();
  GtkWidget *box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *heading = gtk_label_new ("Issues");
  GtkWidget *list = gtk_list_box_new ();

  gtk_widget_add_css_class (heading, "heading");
  gtk_widget_set_halign (heading, GTK_ALIGN_START);
  gtk_widget_set_margin_start (heading, 12);
  gtk_widget_set_margin_end (heading, 12);
  gtk_widget_set_margin_top (heading, 10);
  gtk_widget_set_margin_bottom (heading, 6);

  gtk_list_box_set_selection_mode (GTK_LIST_BOX (list), GTK_SELECTION_NONE);
  gtk_list_box_set_activate_on_single_click (GTK_LIST_BOX (list), TRUE);
  g_signal_connect (list, "row-activated",
                    G_CALLBACK (on_match_row_activated), editor);

  gtk_box_append (GTK_BOX (box), heading);
  gtk_box_append (GTK_BOX (box), list);
  gtk_scrolled_window_set_child (GTK_SCROLLED_WINDOW (scrolled), box);
  gtk_widget_set_size_request (scrolled, 340, -1);

  editor->matches_list = list;
  return scrolled;
}

static GtkWidget *
create_header_bar (Editor *editor)
{
  GtkWidget *header = gtk_header_bar_new ();
  GtkWidget *open = gtk_button_new_from_icon_name ("document-open-symbolic");
  GtkWidget *save = gtk_button_new_from_icon_name ("document-save-symbolic");
  GtkWidget *check_box = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *check_label = gtk_label_new ("Check");
  GtkWidget *check = gtk_switch_new ();
  GtkStringList *names = gtk_string_list_new (NULL);
  guint count = 0;

  gtk_widget_set_tooltip_text (open, "Open a text file");
  gtk_widget_set_tooltip_text (save, "Save the text file");
  g_signal_connect (open, "clicked", G_CALLBACK (on_open_clicked), editor);
  g_signal_connect (save, "clicked", G_CALLBACK (on_save_clicked), editor);

  editor->languages = llg_language_list_supported ();
  editor->codes = g_new0 (char *, editor->languages->len + 1);
  for (guint i = 0; i < editor->languages->len; i++)
    {
      LlgLanguage *language = g_ptr_array_index (editor->languages, i);
      const char *code = llg_language_get_code (language);
      g_autofree char *data_dir = language_data_dir (editor, code);
      g_autofree char *label = NULL;

      if (!llg_language_is_installed (code, data_dir))
        continue;

      editor->codes[count] = g_strdup (code);
      label = g_strdup_printf ("%s (%s)", llg_language_get_name (language), code);
      gtk_string_list_append (names, label);
      count++;
    }

  editor->language_dropdown = gtk_drop_down_new (G_LIST_MODEL (names), NULL);
  g_object_unref (names);

  gtk_switch_set_active (GTK_SWITCH (check), TRUE);
  g_signal_connect (check, "notify::active",
                    G_CALLBACK (on_check_toggled), editor);
  gtk_box_append (GTK_BOX (check_box), check_label);
  gtk_box_append (GTK_BOX (check_box), check);

  editor->spinner = gtk_spinner_new ();
  editor->errors_label = gtk_label_new ("0 issues");

  gtk_header_bar_pack_start (GTK_HEADER_BAR (header), open);
  gtk_header_bar_pack_start (GTK_HEADER_BAR (header), save);
  gtk_header_bar_pack_start (GTK_HEADER_BAR (header),
                             gtk_separator_new (GTK_ORIENTATION_VERTICAL));
  gtk_header_bar_pack_start (GTK_HEADER_BAR (header), editor->language_dropdown);

  gtk_header_bar_pack_end (GTK_HEADER_BAR (header), check_box);
  gtk_header_bar_pack_end (GTK_HEADER_BAR (header), editor->spinner);
  gtk_header_bar_pack_end (GTK_HEADER_BAR (header), editor->errors_label);

  editor->check_switch = check;
  return header;
}

static void
create_window (Editor *editor)
{
  GtkWidget *main_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 0);
  GtkWidget *paned = gtk_paned_new (GTK_ORIENTATION_HORIZONTAL);
  GtkWidget *status_bar = gtk_box_new (GTK_ORIENTATION_HORIZONTAL, 6);
  GtkWidget *text_view_scrolled;
  GtkWidget *header;

  gtk_window_set_default_size (GTK_WINDOW (editor->window), 1000, 650);

  text_view_scrolled = create_text_view (editor);
  header = create_header_bar (editor);
  gtk_window_set_titlebar (GTK_WINDOW (editor->window), header);

  editor->status_label = gtk_label_new ("Ready");
  gtk_widget_set_halign (editor->status_label, GTK_ALIGN_START);
  gtk_widget_set_hexpand (editor->status_label, TRUE);
  gtk_widget_set_margin_start (editor->status_label, 8);
  gtk_widget_set_margin_end (editor->status_label, 8);
  gtk_widget_set_margin_top (editor->status_label, 4);
  gtk_widget_set_margin_bottom (editor->status_label, 4);
  gtk_box_append (GTK_BOX (status_bar), editor->status_label);

  gtk_paned_set_start_child (GTK_PANED (paned), text_view_scrolled);
  gtk_paned_set_end_child (GTK_PANED (paned), create_matches_panel (editor));
  gtk_paned_set_position (GTK_PANED (paned), 640);
  gtk_widget_set_vexpand (paned, TRUE);

  gtk_box_append (GTK_BOX (main_box), paned);
  gtk_box_append (GTK_BOX (main_box),
                  gtk_separator_new (GTK_ORIENTATION_HORIZONTAL));
  gtk_box_append (GTK_BOX (main_box), status_bar);
  gtk_window_set_child (GTK_WINDOW (editor->window), main_box);

  editor->popover = gtk_popover_new ();
  editor->popover_box = gtk_box_new (GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_margin_start (editor->popover_box, 8);
  gtk_widget_set_margin_end (editor->popover_box, 8);
  gtk_widget_set_margin_top (editor->popover_box, 8);
  gtk_widget_set_margin_bottom (editor->popover_box, 8);
  gtk_popover_set_child (GTK_POPOVER (editor->popover), editor->popover_box);
  gtk_widget_set_parent (editor->popover, editor->text_view);
}

static void
select_language (Editor *editor, const char *code)
{
  guint count = g_strv_length (editor->codes);

  for (guint i = 0; i < count; i++)
    {
      if (g_str_equal (editor->codes[i], code))
        {
          gtk_drop_down_set_selected (GTK_DROP_DOWN (editor->language_dropdown), i);
          return;
        }
    }

  gtk_drop_down_set_selected (GTK_DROP_DOWN (editor->language_dropdown), 0);
}

/* ------------------------------------------------------------------------- */
/* Application                                                               */
/* ------------------------------------------------------------------------- */

typedef struct
{
  char *data_root;
} EditorOptions;

static void
editor_options_free (gpointer user_data)
{
  EditorOptions *options = user_data;

  g_free (options->data_root);
  g_free (options);
}

static Editor *
editor_create (GtkApplication *app, EditorOptions *options)
{
  Editor *editor = g_new0 (Editor, 1);

  editor->data_root = g_strdup (options->data_root);
  if (editor->data_root == NULL)
    editor->data_root = g_strdup (g_getenv ("LIBLANGUAGE_DATA_ROOT"));
  editor->ranges = g_array_new (FALSE, FALSE, sizeof (ErrorRange));
  editor->engine = llg_engine_new ();
  editor->window = gtk_application_window_new (app);

  create_window (editor);
  update_title (editor);
  gtk_window_present (GTK_WINDOW (editor->window));

  select_language (editor, "es");
  g_signal_connect (editor->language_dropdown, "notify::selected",
                    G_CALLBACK (on_language_changed), editor);
  on_language_changed (GTK_DROP_DOWN (editor->language_dropdown), NULL, editor);

  return editor;
}

static void
on_activate (GtkApplication *app, gpointer user_data)
{
  editor_create (app, user_data);
}

static void
on_open (GtkApplication *app,
         GFile **files,
         int n_files,
         const char *hint,
         gpointer user_data)
{
  Editor *editor = editor_create (app, user_data);

  if (n_files > 0)
    editor_load_file (editor, files[0]);
}

int
main (int argc, char **argv)
{
  g_autoptr(GtkApplication) app = NULL;
  EditorOptions *options = g_new0 (EditorOptions, 1);
  GOptionEntry entries[] = {
    { "data-root", 0, 0, G_OPTION_ARG_FILENAME, &options->data_root,
      "Root of the liblanguage data directory (contains es/, en/, ...)", "PATH" },
    { NULL }
  };

  app = gtk_application_new ("org.liblanguage.Editor", G_APPLICATION_HANDLES_OPEN);
  g_application_add_main_option_entries (G_APPLICATION (app), entries);

  g_object_set_data_full (G_OBJECT (app), "editor-options", options,
                          (GDestroyNotify) editor_options_free);
  g_signal_connect (app, "activate", G_CALLBACK (on_activate), options);
  g_signal_connect (app, "open", G_CALLBACK (on_open), options);

  return g_application_run (G_APPLICATION (app), argc, argv);
}
