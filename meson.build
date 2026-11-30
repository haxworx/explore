project('explore', 'c', version: '0.1.0', meson_version: '>=0.61',
        default_options: ['c_std=gnu99', 'warning_level=2'])

elementary = dependency('elementary')
eio = dependency('eio')
efreet = dependency('efreet')
ecore_x = dependency('ecore-x', required: false)
ethumb = dependency('ethumb')
explore_config = configuration_data()
explore_config.set10('EXPLORE_HAVE_ECORE_X', ecore_x.found())
explore_config.set_quoted('EXPLORE_THEME_DIR',
                          get_option('prefix') / get_option('datadir') / 'explore/themes')
explore_config.set_quoted('EXPLORE_BUILD_THEME_DIR', meson.project_build_root() / 'data/themes')
explore_config.set_quoted('EXPLORE_BIN_DIR', get_option('prefix') / get_option('bindir'))
explore_config.set_quoted('EXPLORE_BUILD_BIN_DIR', meson.project_build_root() / 'src/bin')
configure_file(output: 'explore_config.h', configuration: explore_config)

explore_inc = include_directories('.')
subdir('data')
subdir('src/lib')
subdir('src/bin')
