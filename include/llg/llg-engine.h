#ifndef LLG_ENGINE_H
#define LLG_ENGINE_H

#include <gio/gio.h>
#include <glib-object.h>

#include <llg/llg-match.h>

G_BEGIN_DECLS

#define LLG_TYPE_ENGINE (llg_engine_get_type ())

G_DECLARE_FINAL_TYPE (LlgEngine, llg_engine, LLG, ENGINE, GObject)

/**
 * LlgEngine:
 *
 * A grammar checking engine wrapping the liblanguage C API.
 *
 * An engine can load several languages. Operations on one engine are
 * serialized internally, so a check may run in a worker thread while
 * another check on the same engine is queued behind it. Loading and
 * unloading a language waits for running checks. The engine itself is
 * thread-safe for the operations exposed here.
 */
LlgEngine *llg_engine_new (void);

/**
 * llg_engine_load_language:
 * @self: a #LlgEngine
 * @lang_code: a language code, e.g. "es" or "en-GB"
 * @data_dir: (nullable): directory with the language data, or %NULL to use
 *   the compiled-in default
 * @error: return location for a #GError
 *
 * Loads a language into the engine. Loading the same language twice is
 * harmless for the editor workflow; unload it with
 * llg_engine_unload_language().
 *
 * Fails with %LLG_ENGINE_ERROR_NOT_FOUND when the language is not installed;
 * llg_language_is_installed() tells it in advance.
 *
 * Returns: %TRUE on success
 */
gboolean llg_engine_load_language (LlgEngine *self,
                                  const char *lang_code,
                                  const char *data_dir,
                                  GError **error);
void llg_engine_load_language_async (LlgEngine *self,
                                    const char *lang_code,
                                    const char *data_dir,
                                    GCancellable *cancellable,
                                    GAsyncReadyCallback callback,
                                    gpointer user_data);
gboolean llg_engine_load_language_finish (LlgEngine *self,
                                         GAsyncResult *result,
                                         GError **error);
gboolean llg_engine_unload_language (LlgEngine *self,
                                    const char *lang_code,
                                    GError **error);
gboolean llg_engine_is_language_loaded (LlgEngine *self,
                                       const char *lang_code);

/**
 * llg_engine_check:
 * @self: a #LlgEngine
 * @lang_code: a loaded language code
 * @text: the UTF-8 text to check
 * @cancellable: (nullable): a #GCancellable, or %NULL
 * @error: return location for a #GError
 *
 * Checks @text. The call can be cancelled through @cancellable; a cancelled
 * check fails with %G_IO_ERROR_CANCELLED.
 *
 * Returns: (transfer full) (element-type LlgMatch): the matches
 */
GPtrArray *llg_engine_check (LlgEngine *self,
                             const char *lang_code,
                             const char *text,
                             GCancellable *cancellable,
                             GError **error);
void llg_engine_check_async (LlgEngine *self,
                             const char *lang_code,
                             const char *text,
                             GCancellable *cancellable,
                             GAsyncReadyCallback callback,
                             gpointer user_data);
/**
 * llg_engine_check_finish:
 * @self: a #LlgEngine
 * @result: the #GAsyncResult from the callback
 * @error: return location for a #GError
 *
 * Returns: (transfer full) (element-type LlgMatch): the matches
 */
GPtrArray *llg_engine_check_finish (LlgEngine *self,
                                   GAsyncResult *result,
                                   GError **error);

guint llg_engine_get_max_suggestions (LlgEngine *self);
void llg_engine_set_max_suggestions (LlgEngine *self,
                                    guint max_suggestions);

G_END_DECLS

#endif /* LLG_ENGINE_H */
