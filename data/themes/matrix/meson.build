matrix_icons = [
  'back', 'forward', 'up', 'refresh', 'list', 'grid', 'split', 'search',
  'menu', 'palette', 'plus', 'size', 'hidden', 'visible', 'grip', 'compass',
  'minimize', 'maximize', 'restore', 'close',
]
artwork = files(
  'images.edc', 'window.edc', 'programs.edc', 'preview.edc',
  'art/explore_frame.svg', 'art/explore_button.svg',
  'art/explore_button_hover.svg', 'art/explore_button_pressed.svg',
  'art/explore_button_focus.svg', 'art/matrix_glass.svg', 'art/matrix_console.svg', 'art/matrix_trace.png',
)
foreach icon : ['folder', 'file', 'photo', 'home', 'trash'] + matrix_icons
  artwork += files('art/explore_' + icon + '.svg')
endforeach
foreach place : retro_places
  artwork += files('art/explore_place_' + place + '.svg')
endforeach
foreach action : explore_actions
  artwork += files('art/explore_action_' + action + '.svg')
endforeach

matrix_edje_command = '"$1" -id "$2" -id "$3" -id "$4" "$5" "$6" && chmod a+r "$6"'
custom_target('explore_matrix',
  input: 'explore_matrix.edc',
  output: 'explore_matrix.edj',
  command: [explore_edje_shell, '-c', matrix_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'art',
            meson.current_source_dir() / '../midnight/icons', explore_app_icon_dir,
            '@INPUT@', '@OUTPUT@'],
  depend_files: retro_artwork + artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/matrix',
)
