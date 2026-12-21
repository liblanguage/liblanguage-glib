gtk_dep = dependency('gtk4', version: '>= 4.12',
  required: get_option('gtk'))

if gtk_dep.found()
  executable('llg-editor', 'editor.c',
    dependencies: [llg_dep, gtk_dep],
    install: true)
endif
