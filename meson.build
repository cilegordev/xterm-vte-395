project('xterm-vte', 'c',
  version: '395',
  license: ['GPL-3.0-or-later', 'X11'],
  meson_version: '>= 1.0.0',
  default_options: [
    'c_std=gnu11',
    'warning_level=2',
    'buildtype=debugoptimized',
  ],
)

cc = meson.get_compiler('c')
gnome = import('gnome')

gtk_dep  = dependency('gtk+-3.0', version: '>= 3.24')
vte_dep  = dependency('vte-2.91', version: '>= 0.74')
glib_dep = dependency('glib-2.0', version: '>= 2.66')
gio_dep  = dependency('gio-2.0')
x11_dep  = dependency('x11', required: get_option('x11'))

prefix     = get_option('prefix')
bindir     = get_option('bindir')
datadir    = get_option('datadir')
sysconfdir = get_option('sysconfdir')
confdir    = sysconfdir / 'xdg' / 'xterm'
docdir     = datadir / 'doc' / meson.project_name()

conf = configuration_data()
conf.set_quoted('XTERM_PATCHLEVEL', meson.project_version())
conf.set_quoted('XTERM_SYSCONFDIR', prefix / confdir)
conf.set('HAVE_X11', x11_dep.found())
configure_file(output: 'xterm-config.h', configuration: conf)

add_project_arguments(
  cc.get_supported_arguments(
    '-Wno-unused-parameter',
    '-Wno-deprecated-declarations',
    '-Wno-missing-field-initializers'),
  '-DGLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_66',
  language: 'c')

# The header bar and search popover are compiled in as a GResource
resources = gnome.compile_resources('xterm-resources',
  'data/ui/xterm.gresource.xml',
  source_dir: 'data',
  c_name: 'xterm')

xterm = executable('xterm',
  ['src/main.c', 'src/config.c', resources],
  dependencies: [gtk_dep, vte_dep, glib_dep, gio_dep, x11_dep],
  install: true)

resize = executable('resize',
  ['src/resize.c'],
  install: true)

install_data('scripts/uxterm', 'scripts/koi8rxterm',
  install_dir: bindir,
  install_mode: 'rwxr-xr-x')

install_data('data/xterm.conf', install_dir: confdir)

install_data('data/xterm.desktop', 'data/uxterm.desktop',
  install_dir: datadir / 'applications')
install_data('data/xterm.appdata.xml',
  install_dir: datadir / 'metainfo')

icondir = datadir / 'icons' / 'hicolor'
install_data('data/icons/xterm-color.svg', 'data/icons/xterm.svg',
  install_dir: icondir / 'scalable' / 'apps')
foreach size : ['16', '32', '48']
  install_data('data/icons/xterm-color_@0@x@0@.xpm'.format(size),
    rename: 'xterm-color.xpm',
    install_dir: icondir / '@0@x@0@'.format(size) / 'apps')
endforeach
install_data('data/icons/xterm-color_48x48.xpm',
  rename: 'xterm-color.xpm',
  install_dir: datadir / 'pixmaps')

install_man('man/xterm.1', 'man/resize.1', 'man/uxterm.1', 'man/koi8rxterm.1')

install_data(
  'README.md', 'LICENSE', 'LICENSE.X11',
  'docs/upstream/ctlseqs.txt', 'docs/upstream/16colors.txt',
  'docs/upstream/README.i18n', 'docs/upstream/THANKS',
  install_dir: docdir)

test('xterm-version', xterm, args: ['-version'])
test('xterm-help', xterm, args: ['-help'])
test('resize-help', resize, args: ['-h'])
test('cli-and-config', find_program('sh'),
  args: [files('tests/cli-test.sh'), xterm],
  env: {'XTERM_TEST_DATA': meson.current_source_dir() / 'data'})

python = find_program('python3', required: false)
if python.found()
  test('no-semicolon-in-comments', python,
    args: [files('tests/check-comments.py'), meson.current_source_dir()])
endif

desktop_validate = find_program('desktop-file-validate', required: false)
if desktop_validate.found()
  test('desktop-xterm', desktop_validate, args: [files('data/xterm.desktop')])
  test('desktop-uxterm', desktop_validate, args: [files('data/uxterm.desktop')])
endif
