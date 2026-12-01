artwork = files(
  'images.edc', 'window.edc', 'programs.edc', 'preview.edc', 'glass.edc', 'refresh.edc',
  'art/tube-bezel.svg', 'art/tuner-panel.svg', 'art/tuning-dial.svg',
  'art/speaker-grille.svg', 'art/tube-glass.svg', 'art/scanlines.svg', 'art/tuning-sweep.svg',
  'art/control-deck.svg',
  'art/control-key-normal.svg', 'art/control-key-hover.svg',
  'art/control-key-pressed.svg', 'art/control-key-focus.svg',
)
foreach icon : elaro_icons + ['photo']
  artwork += files('art/explore_' + icon + '.svg')
endforeach
foreach place : retro_places
  artwork += files('art/explore_place_' + place + '.svg')
endforeach
foreach action : explore_actions
  artwork += files('art/explore_action_' + action + '.svg')
endforeach

custom_target('explore_wooden-crt',
  input: 'explore_wooden-crt.edc',
  output: 'explore_wooden-crt.edj',
  command: [explore_edje_shell, '-c', retro_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'art',
            meson.current_source_dir() / '../midnight/icons', explore_app_icon_dir,
            '@INPUT@', '@OUTPUT@'],
  depend_files: retro_artwork + artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/wooden-crt',
)
