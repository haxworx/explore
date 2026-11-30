explore_edje_cc = find_program('edje_cc')
explore_edje_shell = find_program('sh')
explore_edje_command = '"$1" -id "$2" "$3" "$4" && chmod a+r "$4"'

explore_actions = [
  'transfers', 'open', 'cut', 'copy', 'paste', 'rename', 'favorite',
  'unfavorite', 'delete', 'properties', 'new_folder', 'untrash',
]

foreach theme : ['default', 'midnight', 'atelier']
  subdir(theme)
endforeach

retro_artwork = files(
  'explore_theme.edc',
  'explore_theme_preview.edc',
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
  'refresh', 'plus', 'palette', 'split', 'list', 'grid', 'size',
  'hidden', 'visible', 'grip', 'compass', 'minimize', 'maximize', 'restore', 'close',
]
retro_places = ['desktop', 'documents', 'downloads', 'pictures', 'filesystem']
retro_edje_command = '"$1" -id "$2" -id "$3" "$4" "$5" && chmod a+r "$5"'

foreach theme : ['metallo', 'rephormed']
  subdir(theme)
endforeach
