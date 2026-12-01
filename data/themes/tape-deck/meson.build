artwork = files(
  'images.edc', 'window.edc', 'programs.edc', 'preview.edc',
  'art/explore_frame.svg', 'art/explore_button.svg',
  'art/explore_button_hover.svg', 'art/explore_button_pressed.svg',
  'art/explore_button_focus.svg', 'art/deck_display.svg', 'art/deck_bay.svg',
  'art/deck_reels.svg', 'art/deck_hub.svg',
  'art/explore_back.svg', 'art/explore_forward.svg', 'art/explore_up.svg',
  'art/explore_refresh.svg', 'art/explore_grid.svg', 'art/explore_list.svg',
  'art/explore_split.svg', 'art/explore_search.svg', 'art/explore_action_transfers.svg',
)
foreach icon : ['folder', 'file', 'photo', 'home', 'trash', 'action_favorite']
  artwork += files('art/explore_' + icon + '.svg')
endforeach
foreach place : retro_places
  artwork += files('art/explore_place_' + place + '.svg')
endforeach
foreach icon : elaro_icons
  artwork += files('../crazy-lab/icons/explore_' + icon + '.svg')
endforeach
foreach action : explore_actions
  artwork += files('../crazy-lab/icons/explore_action_' + action + '.svg')
endforeach

tape_edje_command = '"$1" -id "$2" -id "$3" -id "$4" -id "$5" "$6" "$7" && chmod a+r "$7"'
custom_target('explore_tape-deck',
  input: 'explore_tape-deck.edc',
  output: 'explore_tape-deck.edj',
  command: [explore_edje_shell, '-c', tape_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'art',
            meson.current_source_dir() / '../crazy-lab/icons',
            meson.current_source_dir() / '../midnight/icons', explore_app_icon_dir,
            '@INPUT@', '@OUTPUT@'],
  depend_files: retro_artwork + artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/tape-deck',
)
