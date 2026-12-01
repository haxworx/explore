action_artwork = []
foreach action : explore_actions
  action_artwork += files('icons/explore_action_' + action + '.svg')
endforeach

custom_target('explore_midnight',
  input: 'explore_midnight.edc',
  output: 'explore_midnight.edj',
  command: [explore_edje_shell, '-c', explore_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'icons', explore_app_icon_dir, '@INPUT@', '@OUTPUT@'],
  depend_files: action_artwork + explore_app_icon + files(
    '../explore_theme.edc', '../explore_menus.edc', 'icons/explore_menu.svg', '../explore_theme_preview.edc', '../explore_preview_places.edc', '../explore_button.edc', 'icons/explore_shadow.png', 'icons/explore_grip.svg',
    'icons/explore_plus.svg', 'icons/explore_refresh.svg', 'icons/explore_back.svg', 'icons/explore_forward.svg',
    'icons/explore_palette.svg',
    'icons/explore_split.svg',
    'icons/explore_list.svg',
    'icons/explore_grid.svg',
    'icons/explore_size.svg',
    'icons/explore_search.svg',
    'icons/explore_hidden.svg',
    'icons/explore_visible.svg',
    '../explore_widgets.edc', '../explore_selection.edc',
    'icons/explore_frame.svg', 'icons/explore_compass.svg',
    'icons/explore_button.svg', 'icons/explore_button_hover.svg',
    'icons/explore_button_pressed.svg', 'icons/explore_button_focus.svg', 'icons/explore_selection_pattern.svg',
    'icons/explore_folder.svg', 'icons/explore_trash.svg', 'icons/explore_file.svg',
    'icons/explore_up.svg', 'icons/explore_home.svg',
    'icons/explore_minimize.svg', 'icons/explore_maximize.svg', 'icons/explore_restore.svg', 'icons/explore_close.svg',
  ),
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/midnight',
)
