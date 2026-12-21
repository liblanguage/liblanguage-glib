#ifndef LLG_PRIVATE_H
#define LLG_PRIVATE_H

#include <llg/llg.h>
#include <liblanguage/liblanguage.h>

G_BEGIN_DECLS

LlgMatch *llg_match_new_from_ll (const ll_match *match);

GError *llg_error_from_status (int status);

G_END_DECLS

#endif /* LLG_PRIVATE_H */
