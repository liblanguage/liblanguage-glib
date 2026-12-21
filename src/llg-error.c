#include <gio/gio.h>

#include "llg-private.h"

GQuark
llg_engine_error_quark (void)
{
  return g_quark_from_static_string ("llg-engine-error-quark");
}

GError *
llg_error_from_status (int status)
{
  const char *detail = ll_last_error ();
  LlgEngineError code;

  if (status == LL_ERROR_CANCELLED)
    return g_error_new_literal (G_IO_ERROR, G_IO_ERROR_CANCELLED,
                                "Operation was cancelled");

  switch (status)
    {
    case LL_ERROR_INVALID_ARGUMENT:
      code = LLG_ENGINE_ERROR_INVALID_ARGUMENT;
      break;
    case LL_ERROR_OUT_OF_MEMORY:
      code = LLG_ENGINE_ERROR_OUT_OF_MEMORY;
      break;
    case LL_ERROR_UNSUPPORTED_LANGUAGE:
      code = LLG_ENGINE_ERROR_UNSUPPORTED_LANGUAGE;
      break;
    case LL_ERROR_LANGUAGE_NOT_LOADED:
      code = LLG_ENGINE_ERROR_LANGUAGE_NOT_LOADED;
      break;
    case LL_ERROR_LOAD_FAILED:
      code = LLG_ENGINE_ERROR_LOAD_FAILED;
      break;
    case LL_ERROR_CHECK_FAILED:
      code = LLG_ENGINE_ERROR_CHECK_FAILED;
      break;
    case LL_ERROR_TEXT_TOO_LARGE:
      code = LLG_ENGINE_ERROR_TEXT_TOO_LARGE;
      break;
    case LL_ERROR_NOT_SUPPORTED:
      code = LLG_ENGINE_ERROR_NOT_SUPPORTED;
      break;
    case LL_ERROR_ABI_MISMATCH:
      code = LLG_ENGINE_ERROR_ABI_MISMATCH;
      break;
    case LL_ERROR_NOT_FOUND:
      code = LLG_ENGINE_ERROR_NOT_FOUND;
      break;
    default:
      code = LLG_ENGINE_ERROR_CHECK_FAILED;
      break;
    }

  return g_error_new (LLG_ENGINE_ERROR, code, "%s",
                      detail != NULL ? detail : ll_status_name (status));
}
