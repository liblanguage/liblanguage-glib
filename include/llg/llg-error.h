#ifndef LLG_ERROR_H
#define LLG_ERROR_H

#include <glib.h>

G_BEGIN_DECLS

/**
 * LLG_ENGINE_ERROR:
 *
 * Error domain for #LlgEngine operations. Errors in this domain use
 * #LlgEngineError codes.
 *
 * Cancellation is reported through the standard
 * %G_IO_ERROR_CANCELLED error instead.
 */
#define LLG_ENGINE_ERROR (llg_engine_error_quark ())

/**
 * LlgEngineError:
 * @LLG_ENGINE_ERROR_INVALID_ARGUMENT: an argument was invalid
 * @LLG_ENGINE_ERROR_OUT_OF_MEMORY: memory allocation failed
 * @LLG_ENGINE_ERROR_UNSUPPORTED_LANGUAGE: the language code is unknown
 * @LLG_ENGINE_ERROR_LANGUAGE_NOT_LOADED: the language is not loaded in the engine
 * @LLG_ENGINE_ERROR_LOAD_FAILED: the language data is damaged or incomplete
 * @LLG_ENGINE_ERROR_CHECK_FAILED: the grammar check failed
 * @LLG_ENGINE_ERROR_TEXT_TOO_LARGE: the text exceeds the configured limit
 * @LLG_ENGINE_ERROR_NOT_SUPPORTED: the operation is not supported
 * @LLG_ENGINE_ERROR_ABI_MISMATCH: liblanguage ABI mismatch
 * @LLG_ENGINE_ERROR_NOT_FOUND: a rule or category was not found, or there
 *   is no data for the language (it is not installed)
 *
 * Errors reported by #LlgEngine.
 */
typedef enum {
  LLG_ENGINE_ERROR_INVALID_ARGUMENT,
  LLG_ENGINE_ERROR_OUT_OF_MEMORY,
  LLG_ENGINE_ERROR_UNSUPPORTED_LANGUAGE,
  LLG_ENGINE_ERROR_LANGUAGE_NOT_LOADED,
  LLG_ENGINE_ERROR_LOAD_FAILED,
  LLG_ENGINE_ERROR_CHECK_FAILED,
  LLG_ENGINE_ERROR_TEXT_TOO_LARGE,
  LLG_ENGINE_ERROR_NOT_SUPPORTED,
  LLG_ENGINE_ERROR_ABI_MISMATCH,
  LLG_ENGINE_ERROR_NOT_FOUND
} LlgEngineError;

GQuark llg_engine_error_quark (void) G_GNUC_CONST;

G_END_DECLS

#endif /* LLG_ERROR_H */
