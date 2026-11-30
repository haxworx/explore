project('explore', 'c', version: files('VERSION'), license: 'ISC', meson_version: '>=0.61',
        default_options: ['c_std=gnu99', 'warning_level=2'])

elementary = dependency('elementary')
eio = dependency('eio')
efreet = dependency('efreet')
ecore_x = dependency('ecore-x', required: false)
ethumb = dependency('ethumb')
cc = meson.get_compiler('c')
i18n = import('i18n')
intl = cc.find_library('intl', required: false)
gettext_in_libc = cc.has_function('dngettext', prefix: '#include <libintl.h>')
have_gettext = intl.found() or gettext_in_libc
intl_deps = []
if intl.found() and not gettext_in_libc
  intl_deps = [intl]
endif
msgfmt = find_program('msgfmt', native: true, required: false)
build_catalogs = have_gettext and msgfmt.found()

explore_config = configuration_data()
explore_config.set_quoted('EXPLORE_VERSION', meson.project_version())
explore_config.set10('EXPLORE_HAVE_GETTEXT', have_gettext)
explore_config.set10('EXPLORE_BUILD_CATALOGS', build_catalogs)
explore_config.set_quoted('EXPLORE_LOCALE_DIR', get_option('prefix') / get_option('localedir'))
explore_config.set_quoted('EXPLORE_BUILD_LOCALE_DIR', meson.project_build_root() / 'po')
explore_config.set10('EXPLORE_HAVE_ECORE_X', ecore_x.found())
explore_config.set_quoted('EXPLORE_THEME_DIR',
                          get_option('prefix') / get_option('datadir') / 'explore/themes')
explore_config.set_quoted('EXPLORE_BUILD_THEME_DIR', meson.project_build_root() / 'data/themes')
explore_config.set_quoted('EXPLORE_BIN_DIR', get_option('prefix') / get_option('bindir'))
explore_config.set_quoted('EXPLORE_BUILD_BIN_DIR', meson.project_build_root() / 'src/bin')
configure_file(output: 'explore_config.h', configuration: explore_config)

explore_inc = include_directories('.')
if build_catalogs
  subdir('po')
endif
subdir('data')
subdir('src/lib')
subdir('src/bin')
