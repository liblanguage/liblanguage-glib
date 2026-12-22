#include <string.h>

#include <gio/gio.h>
#include <glib/gstdio.h>
#include <llg/llg.h>

typedef struct
{
  GMainLoop *loop;
  GPtrArray *matches;
  GError *error;
} AsyncCheck;

static char *
language_data_dir (const char *code)
{
  const char *root = g_getenv ("LLG_TEST_DATA_ROOT");

  if (root == NULL || *root == '\0')
    return NULL;

  /* Regional variants share the data of the base language. */
  g_autofree char *base = g_strndup (code, strcspn (code, "-"));
  return g_build_filename (root, base, NULL);
}

static gboolean
load_language (LlgEngine *engine, const char *code)
{
  g_autofree char *dir = language_data_dir (code);
  g_autoptr(GError) error = NULL;

  if (llg_engine_load_language (engine, code, dir, &error))
    return TRUE;

  if (dir == NULL)
    {
      g_test_skip ("liblanguage data not available "
                   "(set LLG_TEST_DATA_ROOT or -Dtest_data_root=...)");
      return FALSE;
    }

  g_assert_no_error (error);
  return FALSE;
}

static void
test_supported_languages (void)
{
  g_autoptr(GPtrArray) languages = llg_language_list_supported ();
  gboolean has_spanish = FALSE;
  gboolean has_english = FALSE;

  g_assert_nonnull (languages);
  g_assert_cmpuint (languages->len, >, 0);

  for (guint i = 0; i < languages->len; i++)
    {
      LlgLanguage *language = g_ptr_array_index (languages, i);

      g_assert_nonnull (llg_language_get_code (language));
      g_assert_nonnull (llg_language_get_name (language));

      if (g_str_equal (llg_language_get_code (language), "es"))
        has_spanish = TRUE;
      if (g_str_equal (llg_language_get_code (language), "en"))
        has_english = TRUE;
    }

  g_assert_true (has_spanish);
  g_assert_true (has_english);
}

static void
test_check_sync (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();
  g_autoptr(GError) error = NULL;
  g_autoptr(GPtrArray) matches = NULL;
  const char *text = "LA semana pasada no vino.";

  if (!load_language (engine, "es"))
    return;

  g_assert_true (llg_engine_is_language_loaded (engine, "es"));

  matches = llg_engine_check (engine, "es", text, NULL, &error);
  g_assert_no_error (error);
  g_assert_nonnull (matches);
  g_assert_cmpuint (matches->len, >, 0);

  for (guint i = 0; i < matches->len; i++)
    {
      LlgMatch *match = g_ptr_array_index (matches, i);

      g_assert_nonnull (llg_match_get_rule_id (match));
      g_assert_nonnull (llg_match_get_message (match));
      g_assert_cmpuint (llg_match_get_from (match), <=, llg_match_get_to (match));
      g_assert_cmpuint (llg_match_get_to (match), <=, strlen (text));
      g_assert_cmpuint (llg_match_get_line (match), >=, 1);
      g_assert_cmpuint (llg_match_get_column (match), >=, 1);
    }
}

static void
on_async_check_done (GObject *source, GAsyncResult *result, gpointer user_data)
{
  AsyncCheck *data = user_data;

  data->matches = llg_engine_check_finish (LLG_ENGINE (source), result, &data->error);
  g_main_loop_quit (data->loop);
}

static void
test_check_async (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();
  AsyncCheck data = { 0 };

  if (!load_language (engine, "es"))
    return;

  data.loop = g_main_loop_new (NULL, FALSE);
  llg_engine_check_async (engine, "es", "LA semana pasada no vino.", NULL,
                          on_async_check_done, &data);
  g_main_loop_run (data.loop);

  g_assert_no_error (data.error);
  g_assert_nonnull (data.matches);
  g_assert_cmpuint (data.matches->len, >, 0);

  g_main_loop_unref (data.loop);
  g_clear_pointer (&data.matches, g_ptr_array_unref);
}

static void
test_check_cancelled (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();
  g_autoptr(GCancellable) cancellable = g_cancellable_new ();
  g_autoptr(GError) error = NULL;
  GPtrArray *matches;

  if (!load_language (engine, "es"))
    return;

  g_cancellable_cancel (cancellable);
  matches = llg_engine_check (engine, "es", "LA semana pasada no vino.",
                              cancellable, &error);

  g_assert_null (matches);
  g_assert_error (error, G_IO_ERROR, G_IO_ERROR_CANCELLED);
}

static void
test_unload_language (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();
  g_autoptr(GError) error = NULL;

  if (!load_language (engine, "es"))
    return;

  g_assert_true (llg_engine_unload_language (engine, "es", &error));
  g_assert_no_error (error);
  g_assert_false (llg_engine_is_language_loaded (engine, "es"));

  g_assert_false (llg_engine_unload_language (engine, "es", &error));
  g_assert_error (error, LLG_ENGINE_ERROR, LLG_ENGINE_ERROR_LANGUAGE_NOT_LOADED);
}

static void
test_unsupported_language (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();
  g_autoptr(GError) error = NULL;

  g_assert_false (llg_engine_load_language (engine, "xx", NULL, &error));
  g_assert_error (error, LLG_ENGINE_ERROR, LLG_ENGINE_ERROR_UNSUPPORTED_LANGUAGE);
}

static void
test_missing_and_damaged_data (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();
  g_autoptr(GError) error = NULL;
  g_autofree char *dir = g_dir_make_tmp ("llg-test-XXXXXX", &error);
  g_autofree char *bundle = NULL;

  g_assert_no_error (error);
  bundle = g_build_filename (dir, "language.llpack", NULL);

  g_assert_false (llg_language_is_installed ("xx", dir));
  g_assert_false (llg_language_is_installed ("pt-BR", dir));
  g_assert_false (llg_engine_load_language (engine, "pt-BR", dir, &error));
  g_assert_error (error, LLG_ENGINE_ERROR, LLG_ENGINE_ERROR_NOT_FOUND);
  g_assert_nonnull (strstr (error->message, "not installed"));
  g_clear_error (&error);

  g_assert_true (g_file_set_contents (bundle, "LLBD", -1, &error));
  g_assert_true (llg_language_is_installed ("pt-BR", dir));
  g_assert_false (llg_engine_load_language (engine, "pt-BR", dir, &error));
  g_assert_error (error, LLG_ENGINE_ERROR, LLG_ENGINE_ERROR_LOAD_FAILED);

  g_assert_cmpint (g_remove (bundle), ==, 0);
  g_assert_cmpint (g_rmdir (dir), ==, 0);
}

static void
test_variants (void)
{
  static const struct { const char *code, *text, *rule; } cases[] = {
    { "br", "Me a zo o vont da France.", "BR_TOPO" },
    { "pt-BR", "Eu fui de autocarro para o trabalho.", "PT_BR_SIMPLE_REPLACE" },
    { "de-CH", "Er sagte das er kommt.", "KOMMA_DASS" },
    { "ca-ES-valencia", "El meva casa és gran.", "CONCORDANCES_DET_POSSESSIU" },
  };

  for (gsize i = 0; i < G_N_ELEMENTS (cases); i++)
    {
      g_autoptr(LlgEngine) engine = llg_engine_new ();
      g_autoptr(GError) error = NULL;
      g_autoptr(GPtrArray) matches = NULL;
      g_autofree char *dir = language_data_dir (cases[i].code);

      if (!load_language (engine, cases[i].code))
        return;

      g_assert_true (llg_language_is_installed (cases[i].code, dir));
      matches = llg_engine_check (engine, cases[i].code, cases[i].text, NULL, &error);
      g_assert_no_error (error);
      g_assert_cmpuint (matches->len, ==, 1);
      g_assert_true (g_str_has_prefix (llg_match_get_rule_id (g_ptr_array_index (matches, 0)),
                                       cases[i].rule));
    }
}

static void
test_max_suggestions_property (void)
{
  g_autoptr(LlgEngine) engine = llg_engine_new ();

  g_assert_cmpuint (llg_engine_get_max_suggestions (engine), ==, 0);
  llg_engine_set_max_suggestions (engine, 3);
  g_assert_cmpuint (llg_engine_get_max_suggestions (engine), ==, 3);
}

int
main (int argc, char **argv)
{
  g_test_init (&argc, &argv, NULL);

  g_test_add_func ("/llg/languages/supported", test_supported_languages);
  g_test_add_func ("/llg/engine/check-sync", test_check_sync);
  g_test_add_func ("/llg/engine/check-async", test_check_async);
  g_test_add_func ("/llg/engine/check-cancelled", test_check_cancelled);
  g_test_add_func ("/llg/engine/unload-language", test_unload_language);
  g_test_add_func ("/llg/engine/unsupported-language", test_unsupported_language);
  g_test_add_func ("/llg/engine/missing-and-damaged-data", test_missing_and_damaged_data);
  g_test_add_func ("/llg/engine/variants", test_variants);
  g_test_add_func ("/llg/engine/max-suggestions", test_max_suggestions_property);

  return g_test_run ();
}
