# liblanguage-glib

A GLib/GObject binding for [liblanguage](https://github.com/liblanguage/liblanguage), plus a small GTK4
text editor that grammar-checks what you type.

`liblanguage` is a portable C11 grammar checker built on LanguageTool data.
This repository wraps its engine in a plain GObject API (`LlgEngine`,
`LlgMatch`, `LlgLanguage`) so it can be used from GLib-based applications and,
when GObject Introspection is available, from Python, JavaScript, Vala and
other GI languages.

![Grammar editor](docs/editor.png)

## Features

- `LlgEngine`: a GObject wrapping `ll_engine`, with synchronous and
  asynchronous language loading and text checking.
- `LlgMatch`: boxed match objects with rule id, message, category, UTF-8 byte
  offsets, line/column and suggestions.
- `LlgLanguage`: boxed language descriptions and a helper to list all
  languages supported by the linked liblanguage build;
  `llg_language_is_installed()` tells whether the data of one is there.
- `GCancellable` support for checks; operations on one engine are serialized
  internally so checks can run in worker threads.
- Errors are reported through the `LLG_ENGINE_ERROR` domain (cancellation uses
  `G_IO_ERROR_CANCELLED`).
- `llg-editor`: a GTK4 example editor with wavy underlines, an issues panel
  with one-click suggestions, tooltips and a right-click suggestion popover.

## Layout

| Path | Contents |
|---|---|
| `include/llg/` | Public headers (`llg.h` umbrella header) |
| `src/` | GObject binding implementation |
| `examples/editor.c` | GTK4 grammar editor |
| `tests/test-engine.c` | GLib unit tests for the binding |
| `docs/` | Screenshot and documentation assets |

## Requirements

- GLib, GObject and GIO >= 2.66
- liblanguage 0.3 or later (installed, or a checkout with a `build/` directory)
- GTK >= 4.12 for the example editor (optional)
- Meson >= 1.0 and Ninja

The liblanguage data files (`data/es`, `data/en`, …) are needed at run time.
In a liblanguage checkout they are fetched with `python3 scripts/fetch_data.py`.

## Building

Against an installed liblanguage:

```bash
meson setup build
meson compile -C build
```

Against a liblanguage source tree that already has `build/liblanguage.so`
(the layout used by the sibling checkout):

```bash
meson setup build -Dliblanguage_build_root=/path/to/liblanguage
meson compile -C build
```

The GTK4 editor is built when GTK4 is found; disable it with `-Dgtk=disabled`.
GObject Introspection data is generated when `gobject-introspection-1.0` and
`g-ir-scanner` are available (`-Dintrospection=enabled` to require it).

## Running

```bash
./build/examples/llg-editor --data-root=/path/to/liblanguage/data
# or
LIBLANGUAGE_DATA_ROOT=/path/to/liblanguage/data ./build/examples/llg-editor
```

Open, edit or pass a text file on the command line; the editor checks the text
after a short pause and underlines the matches. The header bar offers the
languages and regional variants whose data is installed, and every match in the right panel applies its suggestion with
one click.

## Using the binding

```c
#include <llg/llg.h>

g_autoptr(LlgEngine) engine = llg_engine_new ();
g_autoptr(GError) error = NULL;
g_autoptr(GPtrArray) matches = NULL;

if (!llg_engine_load_language (engine, "es", "/usr/share/liblanguage/es", &error))
  g_error ("%s", error->message);

matches = llg_engine_check (engine, "es", "LA semana pasada no vino.", NULL, &error);
if (matches == NULL)
  g_error ("%s", error->message);

for (guint i = 0; i < matches->len; i++)
  {
    LlgMatch *match = g_ptr_array_index (matches, i);
    g_print ("%s: %s\n", llg_match_get_rule_id (match),
             llg_match_get_message (match));
  }
```

The asynchronous variant uses the usual GIO pattern:

```c
llg_engine_check_async (engine, "es", text, cancellable,
                        on_check_done, user_data);

/* in the callback */
matches = llg_engine_check_finish (LLG_ENGINE (source), result, &error);
```

Offsets from `llg_match_get_from()`/`llg_match_get_to()` are UTF-8 byte
offsets into the checked text, exactly like the liblanguage C API.

## Tests

```bash
LLG_TEST_DATA_ROOT=/path/to/liblanguage/data meson test -C build
# or, permanently:
meson configure build -Dtest_data_root=/path/to/liblanguage/data
meson test -C build
```

Without language data the data-dependent tests are skipped. The test suite
covers language listing, synchronous and asynchronous checks, cancellation,
unloading, regional variants, missing or damaged data and error mapping.

## License

LGPL-2.1-or-later, the same license as liblanguage. See `LICENSE`.
