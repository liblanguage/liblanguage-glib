#ifndef LLG_MATCH_H
#define LLG_MATCH_H

#include <glib-object.h>

G_BEGIN_DECLS

#define LLG_TYPE_MATCH (llg_match_get_type ())

/**
 * LlgMatch:
 *
 * One rule match produced by llg_engine_check(). Offsets are UTF-8 byte
 * offsets into the checked text and remain valid for the text that was
 * checked. Instances are boxed values owned by the caller; free them with
 * llg_match_free().
 */
typedef struct _LlgMatch LlgMatch;

GType llg_match_get_type (void) G_GNUC_CONST;

LlgMatch *llg_match_copy (LlgMatch *match);
void llg_match_free (LlgMatch *match);

const char *llg_match_get_rule_id (const LlgMatch *match);
const char *llg_match_get_rule_name (const LlgMatch *match);
const char *llg_match_get_category_id (const LlgMatch *match);
const char *llg_match_get_category_name (const LlgMatch *match);
const char *llg_match_get_rule_url (const LlgMatch *match);
const char *llg_match_get_type_name (const LlgMatch *match);
const char *llg_match_get_message (const LlgMatch *match);
const char *llg_match_get_short_message (const LlgMatch *match);
gsize llg_match_get_from (const LlgMatch *match);
gsize llg_match_get_to (const LlgMatch *match);
gsize llg_match_get_line (const LlgMatch *match);
gsize llg_match_get_column (const LlgMatch *match);
const char *const *llg_match_get_suggestions (const LlgMatch *match);
gsize llg_match_get_suggestion_count (const LlgMatch *match);

G_END_DECLS

#endif /* LLG_MATCH_H */
