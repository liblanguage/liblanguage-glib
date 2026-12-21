#include "llg-private.h"

struct _LlgMatch
{
  char *rule_id;
  char *rule_name;
  char *category_id;
  char *category_name;
  char *rule_url;
  char *type;
  char *message;
  char *short_message;
  gsize from;
  gsize to;
  gsize line;
  gsize column;
  char **suggestions;
  gsize suggestion_count;
};

static gpointer
llg_match_boxed_copy (gpointer match)
{
  return llg_match_copy (match);
}

static void
llg_match_boxed_free (gpointer match)
{
  llg_match_free (match);
}

G_DEFINE_BOXED_TYPE (LlgMatch, llg_match,
                     llg_match_boxed_copy, llg_match_boxed_free)

LlgMatch *
llg_match_copy (LlgMatch *match)
{
  LlgMatch *copy;

  g_return_val_if_fail (match != NULL, NULL);

  copy = g_new0 (LlgMatch, 1);
  copy->rule_id = g_strdup (match->rule_id);
  copy->rule_name = g_strdup (match->rule_name);
  copy->category_id = g_strdup (match->category_id);
  copy->category_name = g_strdup (match->category_name);
  copy->rule_url = g_strdup (match->rule_url);
  copy->type = g_strdup (match->type);
  copy->message = g_strdup (match->message);
  copy->short_message = g_strdup (match->short_message);
  copy->from = match->from;
  copy->to = match->to;
  copy->line = match->line;
  copy->column = match->column;
  copy->suggestion_count = match->suggestion_count;
  copy->suggestions = g_new0 (char *, match->suggestion_count + 1);
  if (match->suggestions != NULL)
    for (gsize i = 0; i < match->suggestion_count; i++)
      copy->suggestions[i] = g_strdup (match->suggestions[i]);

  return copy;
}

void
llg_match_free (LlgMatch *match)
{
  if (match == NULL)
    return;

  g_free (match->rule_id);
  g_free (match->rule_name);
  g_free (match->category_id);
  g_free (match->category_name);
  g_free (match->rule_url);
  g_free (match->type);
  g_free (match->message);
  g_free (match->short_message);
  g_strfreev (match->suggestions);
  g_free (match);
}

LlgMatch *
llg_match_new_from_ll (const ll_match *match)
{
  LlgMatch *result = g_new0 (LlgMatch, 1);

  result->rule_id = g_strdup (match->rule_id != NULL ? match->rule_id : "");
  result->rule_name = g_strdup (match->rule_name != NULL ? match->rule_name : "");
  result->category_id = g_strdup (match->category_id != NULL ? match->category_id : "");
  result->category_name = g_strdup (match->category_name != NULL ? match->category_name : "");
  result->rule_url = g_strdup (match->rule_url);
  result->type = g_strdup (match->type != NULL ? match->type : "");
  result->message = g_strdup (match->message != NULL ? match->message : "");
  result->short_message = g_strdup (match->short_message != NULL ? match->short_message : "");
  result->from = match->from;
  result->to = match->to;
  result->line = match->line;
  result->column = match->column;
  result->suggestion_count = match->suggestion_count;
  result->suggestions = g_new0 (char *, match->suggestion_count + 1);
  if (match->suggestions != NULL)
    for (gsize i = 0; i < match->suggestion_count; i++)
      result->suggestions[i] = g_strdup (match->suggestions[i]);

  return result;
}

const char *
llg_match_get_rule_id (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->rule_id;
}

const char *
llg_match_get_rule_name (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->rule_name;
}

const char *
llg_match_get_category_id (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->category_id;
}

const char *
llg_match_get_category_name (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->category_name;
}

const char *
llg_match_get_rule_url (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->rule_url;
}

const char *
llg_match_get_type_name (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->type;
}

const char *
llg_match_get_message (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->message;
}

const char *
llg_match_get_short_message (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return match->short_message;
}

gsize
llg_match_get_from (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, 0);
  return match->from;
}

gsize
llg_match_get_to (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, 0);
  return match->to;
}

gsize
llg_match_get_line (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, 0);
  return match->line;
}

gsize
llg_match_get_column (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, 0);
  return match->column;
}

/**
 * llg_match_get_suggestions:
 * @match: a #LlgMatch
 *
 * Returns the suggestions for this match as a NULL-terminated array of
 * strings, or %NULL when there are none. The array is owned by @match.
 *
 * Returns: (array zero-terminated=1) (transfer none): the suggestions
 */
const char *const *
llg_match_get_suggestions (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, NULL);
  return (const char *const *) match->suggestions;
}

gsize
llg_match_get_suggestion_count (const LlgMatch *match)
{
  g_return_val_if_fail (match != NULL, 0);
  return match->suggestion_count;
}
