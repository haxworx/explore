photon_artwork = files(
  'explore_frame.svg', 'explore_menu.svg', 'explore_button.svg',
  'explore_header_menu.svg', 'explore_control_bank.svg',
  'explore_button_hover.svg', 'explore_button_pressed.svg', 'explore_button_focus.svg',
)

foreach icon : retro_icons
  photon_artwork += files('explore_' + icon + '.svg')
endforeach

foreach action : explore_actions
  photon_artwork += files('explore_action_' + action + '.svg')
endforeach

custom_target('explore_photon',
  input: 'explore_photon.edc',
  output: 'explore_photon.edj',
  command: [explore_edje_shell, '-c', retro_edje_command,
            'explore-edje', explore_edje_cc, meson.current_source_dir(),
            meson.current_source_dir() / '../atelier/icons', explore_app_icon_dir, '@INPUT@', '@OUTPUT@'],
  depend_files: atelier_artwork + photon_artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/photon',
)
