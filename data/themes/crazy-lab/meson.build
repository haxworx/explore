artwork = []
foreach icon : elaro_icons
  artwork += files('icons/explore_' + icon + '.svg')
endforeach
foreach action : explore_actions
  artwork += files('icons/explore_action_' + action + '.svg')
endforeach

custom_target('explore_crazy-lab',
  input: 'explore_crazy-lab.edc',
  output: 'explore_crazy-lab.edj',
  command: [explore_edje_shell, '-c', retro_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'icons',
            meson.current_source_dir() / '../midnight/icons', explore_app_icon_dir,
            '@INPUT@', '@OUTPUT@'],
  depend_files: retro_artwork + artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/crazy-lab',
)
