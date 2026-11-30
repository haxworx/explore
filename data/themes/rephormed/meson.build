artwork = retro_artwork + files(
  'explore_menu.svg',
  'explore_frame.svg', 'explore_wallpaper.svg', 'explore_selection_pattern.svg',
  'explore_selection_tile.svg', 'explore_selection_outline.svg',
  'explore_scroll_vertical.svg', 'explore_scroll_horizontal.svg',
  'explore_list_row.svg', 'explore_list_row_active.svg', 'explore_list_wallpaper.svg',
  'explore_toolbar.svg', 'explore_banner.svg',
  'explore_sidebar_heading.svg', 'explore_sidebar_row.svg', 'explore_sidebar_active.svg', 'explore_button.svg', 'explore_button_hover.svg',
  'explore_button_pressed.svg', 'explore_button_focus.svg', 'explore_close_hover.svg',
)
foreach icon : retro_icons
  artwork += files('explore_' + icon + '.svg')
endforeach

foreach place : retro_places
  artwork += files('explore_place_' + place + '.svg')
endforeach

foreach action : explore_actions
  artwork += files('explore_action_' + action + '.svg')
endforeach

custom_target('explore_' + theme,
  input: 'explore_' + theme + '.edc',
  output: 'explore_' + theme + '.edj',
  command: [explore_edje_shell, '-c', retro_edje_command,
            'explore-edje', explore_edje_cc, meson.current_source_dir(),
            meson.current_source_dir() / '../midnight/icons', explore_app_icon_dir, '@INPUT@', '@OUTPUT@'],
  depend_files: artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes' / theme,
)
