#ifndef LLG_LANGUAGE_H
#define LLG_LANGUAGE_H

#include <glib-object.h>

G_BEGIN_DECLS

#define LLG_TYPE_LANGUAGE (llg_language_get_type ())

/**
 * LlgLanguage:
 *
 * Information about a language supported by liblanguage. Instances are
 * boxed values owned by the caller; free them with llg_language_free().
 */
typedef struct _LlgLanguage LlgLanguage;

GType llg_language_get_type (void) G_GNUC_CONST;

LlgLanguage *llg_language_copy (LlgLanguage *language);
void llg_language_free (LlgLanguage *language);

const char *llg_language_get_code (const LlgLanguage *language);
const char *llg_language_get_name (const LlgLanguage *language);
const char *llg_language_get_locale (const LlgLanguage *language);

GPtrArray *llg_language_list_supported (void);
gboolean llg_language_is_installed (const char *lang_code,
                                    const char *data_dir);

G_END_DECLS

#endif /* LLG_LANGUAGE_H */
