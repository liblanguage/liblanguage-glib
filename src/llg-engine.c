#include <gio/gio.h>

#include "llg-private.h"

struct _LlgEngine
{
  GObject parent_instance;

  ll_engine *engine;
  guint max_suggestions;
  GMutex lock;
  GHashTable *loaded_languages;
};

G_DEFINE_TYPE (LlgEngine, llg_engine, G_TYPE_OBJECT)

enum
{
  PROP_0,
  PROP_MAX_SUGGESTIONS,
  N_PROPERTIES
};

static GParamSpec *properties[N_PROPERTIES];

/* ------------------------------------------------------------------------- */
/* Helpers                                                                   */
/* ------------------------------------------------------------------------- */

static int
check_cancelled_cb (void *user_data)
{
  return g_cancellable_is_cancelled ((GCancellable *) user_data);
}

static gboolean
ensure_engine (LlgEngine *self, GError **error)
{
  int status;

  if (self->engine != NULL)
    return TRUE;

  status = ll_engine_new (&self->engine);
  if (status != LL_OK)
    {
      self->engine = NULL;
      g_set_error (error, LLG_ENGINE_ERROR, LLG_ENGINE_ERROR_LOAD_FAILED,
                   "%s", ll_last_error () != NULL ? ll_last_error ()
                                                  : "Could not create the liblanguage engine");
      return FALSE;
    }

  return TRUE;
}

static GPtrArray *
matches_from_result (ll_result *result)
{
  GPtrArray *matches;
  size_t count;

  matches = g_ptr_array_new_with_free_func ((GDestroyNotify) llg_match_free);
  count = ll_result_count (result);

  for (size_t i = 0; i < count; i++)
    {
      const ll_match *match = ll_result_get (result, i);

      if (match != NULL)
        g_ptr_array_add (matches, llg_match_new_from_ll (match));
    }

  return matches;
}

/* Must be called without holding the engine lock. */
static GPtrArray *
check_internal (LlgEngine *self,
                const char *lang_code,
                const char *text,
                GCancellable *cancellable,
                GError **error)
{
  ll_check_options options = LL_CHECK_OPTIONS_INIT;
  ll_result *result = NULL;
  GPtrArray *matches;
  int status;

  g_mutex_lock (&self->lock);

  if (!ensure_engine (self, error))
    {
      g_mutex_unlock (&self->lock);
      return NULL;
    }

  options.max_suggestions = self->max_suggestions;
  if (cancellable != NULL)
    {
      options.cancel = check_cancelled_cb;
      options.cancel_user_data = cancellable;
    }

  status = ll_check (self->engine, lang_code, text, &options, &result);
  g_mutex_unlock (&self->lock);

  if (status != LL_OK)
    {
      g_propagate_error (error, llg_error_from_status (status));
      return NULL;
    }

  matches = matches_from_result (result);
  ll_result_free (result);
  return matches;
}

/* ------------------------------------------------------------------------- */
/* GObject plumbing                                                          */
/* ------------------------------------------------------------------------- */

static void
llg_engine_finalize (GObject *object)
{
  LlgEngine *self = LLG_ENGINE (object);

  g_clear_pointer (&self->engine, ll_engine_free);
  g_clear_pointer (&self->loaded_languages, g_hash_table_unref);
  g_mutex_clear (&self->lock);

  G_OBJECT_CLASS (llg_engine_parent_class)->finalize (object);
}

static void
llg_engine_get_property (GObject *object,
                         guint property_id,
                         GValue *value,
                         GParamSpec *pspec)
{
  LlgEngine *self = LLG_ENGINE (object);

  switch (property_id)
    {
    case PROP_MAX_SUGGESTIONS:
      g_mutex_lock (&self->lock);
      g_value_set_uint (value, self->max_suggestions);
      g_mutex_unlock (&self->lock);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
      break;
    }
}

static void
llg_engine_set_property (GObject *object,
                         guint property_id,
                         const GValue *value,
                         GParamSpec *pspec)
{
  LlgEngine *self = LLG_ENGINE (object);

  switch (property_id)
    {
    case PROP_MAX_SUGGESTIONS:
      g_mutex_lock (&self->lock);
      self->max_suggestions = g_value_get_uint (value);
      g_mutex_unlock (&self->lock);
      break;
    default:
      G_OBJECT_WARN_INVALID_PROPERTY_ID (object, property_id, pspec);
      break;
    }
}

static void
llg_engine_class_init (LlgEngineClass *klass)
{
  GObjectClass *object_class = G_OBJECT_CLASS (klass);

  object_class->finalize = llg_engine_finalize;
  object_class->get_property = llg_engine_get_property;
  object_class->set_property = llg_engine_set_property;

  /**
   * LlgEngine:max-suggestions:
   *
   * Maximum number of suggestions returned per match; 0 means unlimited.
   */
  properties[PROP_MAX_SUGGESTIONS] =
    g_param_spec_uint ("max-suggestions", NULL, NULL,
                       0, G_MAXUINT, 0,
                       G_PARAM_READWRITE | G_PARAM_STATIC_STRINGS | G_PARAM_EXPLICIT_NOTIFY);

  g_object_class_install_properties (object_class, N_PROPERTIES, properties);
}

static void
llg_engine_init (LlgEngine *self)
{
  g_mutex_init (&self->lock);
  self->loaded_languages = g_hash_table_new_full (g_str_hash, g_str_equal, g_free, NULL);
}

/* ------------------------------------------------------------------------- */
/* Public API                                                                */
/* ------------------------------------------------------------------------- */

LlgEngine *
llg_engine_new (void)
{
  return g_object_new (LLG_TYPE_ENGINE, NULL);
}

gboolean
llg_engine_load_language (LlgEngine *self,
                          const char *lang_code,
                          const char *data_dir,
                          GError **error)
{
  int status;

  g_return_val_if_fail (LLG_IS_ENGINE (self), FALSE);
  g_return_val_if_fail (lang_code != NULL, FALSE);
  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);

  g_mutex_lock (&self->lock);

  if (!ensure_engine (self, error))
    {
      g_mutex_unlock (&self->lock);
      return FALSE;
    }

  status = ll_engine_load_language (self->engine, lang_code, data_dir);
  if (status == LL_OK)
    g_hash_table_add (self->loaded_languages, g_strdup (lang_code));

  g_mutex_unlock (&self->lock);

  if (status != LL_OK)
    {
      g_propagate_error (error, llg_error_from_status (status));
      return FALSE;
    }

  return TRUE;
}

typedef struct
{
  LlgEngine *engine;
  char *lang_code;
  char *data_dir;
} LoadData;

static void
load_data_free (LoadData *data)
{
  g_free (data->lang_code);
  g_free (data->data_dir);
  g_free (data);
}

static void
load_language_thread (GTask *task,
                      gpointer source_object,
                      gpointer task_data,
                      GCancellable *cancellable)
{
  LoadData *data = task_data;
  GError *error = NULL;

  if (g_task_return_error_if_cancelled (task))
    return;

  if (llg_engine_load_language (data->engine, data->lang_code, data->data_dir, &error))
    g_task_return_boolean (task, TRUE);
  else
    g_task_return_error (task, error);
}

void
llg_engine_load_language_async (LlgEngine *self,
                               const char *lang_code,
                               const char *data_dir,
                               GCancellable *cancellable,
                               GAsyncReadyCallback callback,
                               gpointer user_data)
{
  GTask *task;
  LoadData *data;

  g_return_if_fail (LLG_IS_ENGINE (self));
  g_return_if_fail (lang_code != NULL);

  task = g_task_new (self, cancellable, callback, user_data);
  g_task_set_source_tag (task, llg_engine_load_language_async);

  data = g_new0 (LoadData, 1);
  data->engine = self;
  data->lang_code = g_strdup (lang_code);
  data->data_dir = g_strdup (data_dir);
  g_task_set_task_data (task, data, (GDestroyNotify) load_data_free);

  g_task_run_in_thread (task, load_language_thread);
  g_object_unref (task);
}

gboolean
llg_engine_load_language_finish (LlgEngine *self,
                                GAsyncResult *result,
                                GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, self), FALSE);

  return g_task_propagate_boolean (G_TASK (result), error);
}

gboolean
llg_engine_unload_language (LlgEngine *self,
                           const char *lang_code,
                           GError **error)
{
  int status;
  gboolean has_engine;

  g_return_val_if_fail (LLG_IS_ENGINE (self), FALSE);
  g_return_val_if_fail (lang_code != NULL, FALSE);
  g_return_val_if_fail (error == NULL || *error == NULL, FALSE);

  g_mutex_lock (&self->lock);

  has_engine = self->engine != NULL;
  if (has_engine)
    status = ll_engine_unload_language (self->engine, lang_code);
  else
    status = LL_ERROR_LANGUAGE_NOT_LOADED;

  if (status == LL_OK)
    g_hash_table_remove (self->loaded_languages, lang_code);

  g_mutex_unlock (&self->lock);

  if (status != LL_OK)
    {
      if (!has_engine)
        g_set_error_literal (error, LLG_ENGINE_ERROR, LLG_ENGINE_ERROR_LANGUAGE_NOT_LOADED,
                             "Language is not loaded");
      else
        g_propagate_error (error, llg_error_from_status (status));
      return FALSE;
    }

  return TRUE;
}

gboolean
llg_engine_is_language_loaded (LlgEngine *self,
                              const char *lang_code)
{
  gboolean loaded;

  g_return_val_if_fail (LLG_IS_ENGINE (self), FALSE);
  g_return_val_if_fail (lang_code != NULL, FALSE);

  g_mutex_lock (&self->lock);
  loaded = g_hash_table_contains (self->loaded_languages, lang_code);
  g_mutex_unlock (&self->lock);

  return loaded;
}

GPtrArray *
llg_engine_check (LlgEngine *self,
                  const char *lang_code,
                  const char *text,
                  GCancellable *cancellable,
                  GError **error)
{
  g_return_val_if_fail (LLG_IS_ENGINE (self), NULL);
  g_return_val_if_fail (lang_code != NULL, NULL);
  g_return_val_if_fail (text != NULL, NULL);
  g_return_val_if_fail (error == NULL || *error == NULL, NULL);

  if (cancellable != NULL && g_cancellable_is_cancelled (cancellable))
    {
      g_set_error_literal (error, G_IO_ERROR, G_IO_ERROR_CANCELLED,
                           "Operation was cancelled");
      return NULL;
    }

  return check_internal (self, lang_code, text, cancellable, error);
}

typedef struct
{
  LlgEngine *engine;
  char *lang_code;
  char *text;
  GCancellable *cancellable;
} CheckData;

static void
check_data_free (CheckData *data)
{
  g_free (data->lang_code);
  g_free (data->text);
  g_clear_object (&data->cancellable);
  g_free (data);
}

static void
check_thread (GTask *task,
              gpointer source_object,
              gpointer task_data,
              GCancellable *cancellable)
{
  CheckData *data = task_data;
  GError *error = NULL;
  GPtrArray *matches;

  if (g_task_return_error_if_cancelled (task))
    return;

  matches = check_internal (data->engine, data->lang_code, data->text,
                            data->cancellable, &error);
  if (matches != NULL)
    g_task_return_pointer (task, matches, (GDestroyNotify) g_ptr_array_unref);
  else
    g_task_return_error (task, error);
}

void
llg_engine_check_async (LlgEngine *self,
                        const char *lang_code,
                        const char *text,
                        GCancellable *cancellable,
                        GAsyncReadyCallback callback,
                        gpointer user_data)
{
  GTask *task;
  CheckData *data;

  g_return_if_fail (LLG_IS_ENGINE (self));
  g_return_if_fail (lang_code != NULL);
  g_return_if_fail (text != NULL);

  task = g_task_new (self, cancellable, callback, user_data);
  g_task_set_source_tag (task, llg_engine_check_async);

  data = g_new0 (CheckData, 1);
  data->engine = self;
  data->lang_code = g_strdup (lang_code);
  data->text = g_strdup (text);
  data->cancellable = cancellable != NULL ? g_object_ref (cancellable) : NULL;
  g_task_set_task_data (task, data, (GDestroyNotify) check_data_free);

  g_task_run_in_thread (task, check_thread);
  g_object_unref (task);
}

GPtrArray *
llg_engine_check_finish (LlgEngine *self,
                         GAsyncResult *result,
                         GError **error)
{
  g_return_val_if_fail (g_task_is_valid (result, self), NULL);

  return g_task_propagate_pointer (G_TASK (result), error);
}

guint
llg_engine_get_max_suggestions (LlgEngine *self)
{
  guint value;

  g_return_val_if_fail (LLG_IS_ENGINE (self), 0);

  g_object_get (self, "max-suggestions", &value, NULL);
  return value;
}

void
llg_engine_set_max_suggestions (LlgEngine *self,
                               guint max_suggestions)
{
  g_return_if_fail (LLG_IS_ENGINE (self));

  g_object_set (self, "max-suggestions", max_suggestions, NULL);
}
