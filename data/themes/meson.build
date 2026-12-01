explore_edje_cc = find_program('edje_cc')
explore_edje_shell = find_program('sh')
explore_app_icon_dir = meson.current_source_dir() / '../icons'
explore_app_icon = files('../icons/explore.svg')
explore_edje_command = '"$1" -id "$2" -id "$3" "$4" "$5" && chmod a+r "$5"'

explore_actions = [
  'transfers', 'about', 'open', 'cut', 'copy', 'paste', 'rename', 'favorite',
  'unfavorite', 'delete', 'properties', 'new_folder', 'untrash',
]

foreach theme : ['default', 'midnight', 'atelier']
  subdir(theme)
endforeach

retro_artwork = explore_app_icon + files(
  'explore_theme.edc',
  'explore_menus.edc',
  'explore_theme_preview.edc',
  'explore_preview_browser.edc',
  'explore_preview_places.edc',
  'explore_places.edc',
  'explore_scroller.edc',
  'explore_dialogs.edc',
  'explore_button.edc',
  'explore_widgets.edc',
  'explore_selection.edc',
)
retro_artwork += files('midnight/icons/explore_shadow.png')
retro_icons = [
  'folder', 'file', 'photo', 'trash', 'back', 'forward', 'up', 'home',
  'refresh', 'plus', 'palette', 'split', 'list', 'grid', 'size', 'search',
  'hidden', 'visible', 'grip', 'compass', 'minimize', 'maximize', 'restore', 'close',
]
retro_places = ['desktop', 'documents', 'downloads', 'pictures', 'filesystem']
retro_edje_command = '"$1" -id "$2" -id "$3" -id "$4" "$5" "$6" && chmod a+r "$6"'

foreach theme : ['metallo', 'rephormed', 'silver-surfer']
  subdir(theme)
endforeach

subdir('photon')

elaro_icons = [
  'back', 'button', 'button_focus', 'button_hover', 'button_pressed', 'close',
  'compass', 'file', 'folder', 'forward', 'frame', 'grid', 'grip', 'hidden',
  'home', 'list', 'maximize', 'menu', 'minimize', 'palette', 'plus', 'refresh',
  'restore', 'search', 'selection_pattern', 'size', 'split', 'trash', 'up', 'visible',
]

foreach theme : ['observatory', 'crazy-lab']
  subdir(theme)
endforeach
subdir('valve')
subdir('matrix')
subdir('tape-deck')
subdir('steampunk')
subdir('wooden-crt')
subdir('afterhours')
