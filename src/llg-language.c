#include "llg-private.h"

struct _LlgLanguage
{
  char *code;
  char *name;
  char *locale;
};

static gpointer
llg_language_boxed_copy (gpointer language)
{
  return llg_language_copy (language);
}

static void
llg_language_boxed_free (gpointer language)
{
  llg_language_free (language);
}

G_DEFINE_BOXED_TYPE (LlgLanguage, llg_language,
                     llg_language_boxed_copy, llg_language_boxed_free)

LlgLanguage *
llg_language_copy (LlgLanguage *language)
{
  LlgLanguage *copy;

  g_return_val_if_fail (language != NULL, NULL);

  copy = g_new0 (LlgLanguage, 1);
  copy->code = g_strdup (language->code);
  copy->name = g_strdup (language->name);
  copy->locale = g_strdup (language->locale);
  return copy;
}

void
llg_language_free (LlgLanguage *language)
{
  if (language == NULL)
    return;

  g_free (language->code);
  g_free (language->name);
  g_free (language->locale);
  g_free (language);
}

const char *
llg_language_get_code (const LlgLanguage *language)
{
  g_return_val_if_fail (language != NULL, NULL);
  return language->code;
}

const char *
llg_language_get_name (const LlgLanguage *language)
{
  g_return_val_if_fail (language != NULL, NULL);
  return language->name;
}

const char *
llg_language_get_locale (const LlgLanguage *language)
{
  g_return_val_if_fail (language != NULL, NULL);
  return language->locale;
}

/**
 * llg_language_list_supported:
 *
 * Lists the languages supported by the linked liblanguage library.
 *
 * Returns: (transfer full) (element-type LlgLanguage): a #GPtrArray of
 *   #LlgLanguage
 */
GPtrArray *
llg_language_list_supported (void)
{
  GPtrArray *languages;
  size_t count;

  languages = g_ptr_array_new_with_free_func ((GDestroyNotify) llg_language_free);
  count = ll_supported_language_count ();

  for (size_t i = 0; i < count; i++)
    {
      ll_language_info info = LL_LANGUAGE_INFO_INIT;
      LlgLanguage *language;

      if (ll_supported_language_info (i, &info) != LL_OK)
        continue;

      language = g_new0 (LlgLanguage, 1);
      language->code = g_strdup (info.code);
      language->name = g_strdup (info.name);
      language->locale = g_strdup (info.locale);
      g_ptr_array_add (languages, language);
    }

  return languages;
}

/**
 * llg_language_is_installed:
 * @lang_code: a language code, e.g. "es" or "en-GB"
 * @data_dir: (nullable): directory with the language data, or %NULL to use
 *   the compiled-in default
 *
 * Checks whether there is data for a language, without loading it. A regional
 * variant uses the data of its base language: for "en-GB", @data_dir is the
 * directory of "en". Damaged data counts as installed; loading it fails with
 * %LLG_ENGINE_ERROR_LOAD_FAILED.
 *
 * Returns: %TRUE if there is data for the language
 */
gboolean
llg_language_is_installed (const char *lang_code,
                           const char *data_dir)
{
  g_return_val_if_fail (lang_code != NULL, FALSE);

  return ll_language_is_installed (lang_code, data_dir) != 0;
}
