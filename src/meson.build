llg_sources = files(
  'llg-engine.c',
  'llg-error.c',
  'llg-language.c',
  'llg-match.c',
)

llg_lib = library('llg',
  llg_sources,
  include_directories: llg_inc,
  dependencies: [glib_dep, gobject_dep, gio_dep, ll_dep],
  version: meson.project_version(),
  soversion: '0',
  install: true,
)

llg_dep = declare_dependency(
  link_with: llg_lib,
  include_directories: llg_inc,
  dependencies: [glib_dep, gobject_dep, gio_dep],
)

install_headers(llg_headers, subdir: 'llg-1.0/llg')

pc_conf = configuration_data()
pc_conf.set('prefix', get_option('prefix'))
pc_conf.set('libdir', join_paths(get_option('prefix'), get_option('libdir')))
pc_conf.set('includedir', join_paths(get_option('prefix'), get_option('includedir')))
pc_conf.set('version', meson.project_version())

configure_file(input: 'llg.pc.in',
  output: 'llg-1.0.pc',
  configuration: pc_conf,
  install_dir: join_paths(get_option('libdir'), 'pkgconfig'))

if get_option('introspection').allowed()
  gir_dep = dependency('gobject-introspection-1.0',
    required: get_option('introspection'))
  if gir_dep.found()
    gnome = import('gnome')
    gnome.generate_gir(llg_lib,
      sources: llg_sources + llg_headers,
      namespace: 'Llg',
      nsversion: '1.0',
      identifier_prefix: 'Llg',
      symbol_prefix: 'llg',
      includes: ['GLib-2.0', 'GObject-2.0', 'Gio-2.0'],
      install: true,
      extra_args: ['--quiet'])
  endif
endif
