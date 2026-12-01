artwork = files(
  'images.edc', 'window.edc', 'hardware.edc', 'programs.edc', 'preview.edc', 'places.edc', 'sounds.edc',
  'art/explore_frame.svg', 'art/explore_folder.svg', 'art/explore_file.svg',
  'art/explore_photo.svg', 'art/afterhours-rack.svg', 'art/afterhours-record.svg',
  'art/afterhours-fader.svg', 'art/afterhours-arm.svg', 'art/afterhours-led-strip.svg',
  'art/afterhours-platter-a.svg', 'art/afterhours-platter-b.svg',
  'art/afterhours-key.svg', 'art/afterhours-key-hover.svg',
  'art/afterhours-key-down.svg', 'art/afterhours-key-focus.svg',
  'art/explore_home.svg', 'art/explore_trash.svg', 'art/explore_action_favorite.svg',
  'art/afterhours-channel.svg', 'art/afterhours-channel-lit.svg',
  'art/afterhours-bay.svg', 'art/afterhours-bay-lit.svg', 'art/afterhours-mat.svg',
  'art/explore_scroll_vertical.svg', 'art/explore_scroll_horizontal.svg',
  'art/explore_menu.svg', 'art/afterhours-scratch.wav',
)
foreach icon : elaro_icons
  artwork += files('../crazy-lab/icons/explore_' + icon + '.svg')
endforeach
foreach place : retro_places
  artwork += files('art/explore_place_' + place + '.svg')
endforeach
foreach action : explore_actions
  artwork += files('../crazy-lab/icons/explore_action_' + action + '.svg')
endforeach

afterhours_edje_command = '"$1" -id "$2" -sd "$2" -id "$3" -id "$4" -id "$5" "$6" "$7" && chmod a+r "$7"'
custom_target('explore_afterhours',
  input: 'explore_afterhours.edc',
  output: 'explore_afterhours.edj',
  command: [explore_edje_shell, '-c', afterhours_edje_command, 'explore-edje',
            explore_edje_cc, meson.current_source_dir() / 'art',
            meson.current_source_dir() / '../crazy-lab/icons',
            meson.current_source_dir() / '../midnight/icons', explore_app_icon_dir,
            '@INPUT@', '@OUTPUT@'],
  depend_files: retro_artwork + artwork,
  env: ['EINA_LOG_LEVEL=0', 'ECORE_NO_SYSTEM_MODULES=1'],
  build_by_default: true,
  install: true,
  install_mode: 'rw-r--r--',
  install_dir: get_option('datadir') / 'explore/themes/afterhours',
)
