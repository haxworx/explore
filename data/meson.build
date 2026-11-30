if build_catalogs
  custom_target(
    'explore-desktop',
    input: 'explore.desktop.in',
    output: 'explore.desktop',
    command: [msgfmt, '--desktop', '-d', meson.project_source_root() / 'po',
              '--template', '@INPUT@', '-o', '@OUTPUT@'],
    depends: explore_catalogs[0],
    depend_files: files('../po/LINGUAS'),
    install: true,
    install_dir: get_option('datadir') / 'applications',
  )
else
  install_data('explore.desktop.in', rename: 'explore.desktop',
               install_dir: get_option('datadir') / 'applications')
endif
install_data('icons/explore.svg', install_dir: get_option('datadir') / 'icons/hicolor/scalable/apps')
subdir('themes')
