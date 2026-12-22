project('liblanguage-glib', 'c',
  version: '0.1.0',
  license: 'LGPL-2.1-or-later',
  meson_version: '>= 1.0.0',
  default_options: [
    'c_std=c11',
    'warning_level=2',
    'buildtype=debugoptimized',
  ])

# The GObject signal callbacks have the signature required by the signal,
# so some parameters are intentionally unused.
add_project_arguments('-Wno-unused-parameter', language: 'c')

glib_req = '>= 2.66'
glib_dep = dependency('glib-2.0', version: glib_req)
gobject_dep = dependency('gobject-2.0', version: glib_req)
gio_dep = dependency('gio-2.0', version: glib_req)

# liblanguage can come from pkg-config (installed) or from a source/build
# tree with -Dliblanguage_build_root=/path/to/liblanguage.
ll_build_root = get_option('liblanguage_build_root')
if ll_build_root != ''
  ll_inc = include_directories(ll_build_root / 'include')
  ll_lib = meson.get_compiler('c').find_library('language',
    dirs: [ll_build_root / 'build'],
    required: true)
  ll_dep = declare_dependency(
    dependencies: ll_lib,
    include_directories: ll_inc,
    link_args: ['-Wl,-rpath,' + (ll_build_root / 'build')],
  )
else
  ll_dep = dependency('liblanguage', version: '>= 0.3.0')
endif

llg_inc = include_directories('include')

llg_headers = files(
  'include/llg/llg.h',
  'include/llg/llg-engine.h',
  'include/llg/llg-error.h',
  'include/llg/llg-language.h',
  'include/llg/llg-match.h',
)

subdir('src')
subdir('examples')
subdir('tests')
