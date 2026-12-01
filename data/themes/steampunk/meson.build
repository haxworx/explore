artwork = files(
  'images.edc', 'window.edc', 'programs.edc', 'preview.edc',
  'art/explore_frame.svg', 'art/chamber.svg', 'art/gear.svg',
  'art/pinion.svg', 'art/gauge.svg', 'art/hammered-bronze.png', 'art/engine-room.png',
  '../metallo/explore_scroll_vertical.svg', '../metallo/explore_scroll_horizontal.svg',
)
foreach icon : ['folder', 'file', 'photo', 'home', 'trash', 'action_favorite']
  artwork += files('../valve/art/explore_' + icon + '.svg')
endforeach
foreach place : retro_places
  artwork += files('../valve/art/explore_place_' + place + '.svg')
endforeach
foreach icon : elaro_icons
  artwork += files('../crazy-lab/icons/explore_' + icon + '.svg')
endforeach
foreach action : explore_actions
  artwork += files('../crazy-lab/icons/explore_action_' + action + '.svg')
endforeach

foreach state : ['', '_hover', '_pressed', '_focus']
  artwork += files('../valve/art/explore_button' + state + '.svg')
endforeach
artwork += files('../valve/art/valve_recess.svg')

steampunk_edje_command = '"$1" -id "$2" -id "$3" -id "$4" -id "$5" -id "$6" -id "$7" "$8" "$9" && chmod a+r "$9"'
custom_target('explore_steampunk',
  input: 'explore_steampunk.edc',
  output: 'explore_steampunk.edj',
  command: [explore_edje_shell, '-c', steampunk_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'art',
            meson.current_source_dir() / '../valve/art',
            meson.current_source_dir() / '../crazy-lab/icons',
            meson.current_source_dir() / '../midnight/icons',
            meson.current_source_dir() / '../metallo', explore_app_icon_dir,
            '@INPUT@', '@OUTPUT@'],
  depend_files: retro_artwork + artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/steampunk',
)
